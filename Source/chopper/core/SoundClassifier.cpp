#include "SoundClassifier.h"
#include <algorithm>
#include <cmath>

namespace chopper
{

namespace
{
    inline float sig (float x, float centre, float width) { return 1.f / (1.f + std::exp (-(x - centre) / width)); }
    inline float lg (float x) { return std::log2 (std::max (x, 1e-6f)); }

    /** Perceived length: attack plus the time to fall 20 dB, not the faint tail. */
    inline float effectiveLength (const SliceFeatures& f)
    {
        return (float) std::min (f.durationSec, f.attackSec + f.decaySec + 0.01);
    }
}

Memberships SoundClassifier::memberships (const SliceFeatures& f) const
{
    const auto& p = params;
    Memberships m {};
    const float len = effectiveLength (f);

    m.sharp = 1.f - sig (lg ((float) f.attackSec), lg (p.sharpAttackSec), 0.5f);
    m.sharp *= 0.6f + 0.4f * sig (lg (f.fluxPeak), lg (3.f), 0.8f);
    if (f.softOnset) m.sharp *= 0.5f;
    m.soft = 1.f - m.sharp;

    m.veryShort = 1.f - sig (lg (len), lg (p.veryShortSec), 0.35f);
    m.shortish  = 1.f - sig (lg (len), lg (p.shortSec), 0.45f);
    m.longish   = sig (lg (len), lg (p.longSec), 0.45f);

    m.low    = sig (f.bandRatio[0], p.lowShare, 0.08f);
    m.dark   = 1.f - sig (lg (f.centroidHz), lg (p.darkHz), 0.4f);
    m.bright = sig (lg (f.centroidHz), lg (p.brightHz), 0.35f);

    m.noisy = sig (f.flatness, p.noisyFlatness, 0.06f);
    m.tonal = sig (f.pitchStrength, p.tonalShare, 0.07f) * (1.f - 0.7f * m.noisy);
    return m;
}

void SoundClassifier::classify (Slice& s) const
{
    const auto& f = s.features;
    const auto m = memberships (f);
    const float mid = (1.f - m.low) * (1.f - m.bright);

    auto& sc = s.typeScores;
    sc[(int) SoundType::LowHit]   = m.sharp * (1.f - m.longish) * m.low * (0.5f + 0.5f * m.dark);
    sc[(int) SoundType::MidHit]   = m.sharp * (1.f - m.veryShort) * (1.f - m.longish) * (0.3f + 0.7f * mid)
                                    * (1.f - m.low) * (0.4f + 0.6f * m.noisy) * (1.f - 0.6f * m.tonal);
    sc[(int) SoundType::HighHit]  = std::pow (m.sharp, 0.7f) * (1.f - m.longish) * m.bright
                                    * (0.3f + 0.7f * m.noisy) * (1.f - m.low) * (1.f - 0.5f * m.tonal);
    sc[(int) SoundType::Click]    = m.veryShort * m.sharp * (1.f - 0.5f * m.low);
    sc[(int) SoundType::TonalHit] = m.sharp * m.tonal * (1.f - 0.6f * m.longish) * (1.f - 0.5f * m.veryShort);
    sc[(int) SoundType::Shaker]   = (1.f - 0.6f * m.sharp) * m.noisy * (1.f - m.low) * (1.f - 0.5f * m.longish)
                                    * (1.f - m.veryShort) * (1.f - 0.5f * m.tonal);
    sc[(int) SoundType::Tone]     = m.tonal * (0.3f + 0.7f * std::max (m.longish, m.soft)) * (1.f - m.veryShort);
    sc[(int) SoundType::Texture]  = m.longish * (1.f - m.tonal) * (0.5f + 0.5f * m.noisy) * (1.f - 0.5f * m.sharp);

    int best = 0, second = -1;
    for (int t = 1; t < numSoundTypes; ++t)
        if (sc[(size_t) t] > sc[(size_t) best]) best = t;
    for (int t = 0; t < numSoundTypes; ++t)
        if (t != best && (second < 0 || sc[(size_t) t] > sc[(size_t) second])) second = t;

    const float b1 = sc[(size_t) best], b2 = sc[(size_t) second];
    s.type = (SoundType) best;
    s.confidence = b1 > 1e-6f ? std::clamp ((b1 - b2) / b1, 0.f, 1.f) : 0.f;

    // Quality: loud vs floor, isolated, confidently typed, not chopped off.
    const float snrQ   = sig (f.snrDb, 15.f, 4.f);
    const float isoQ   = 1.f - 0.8f * sig (f.preEnergyDb, -10.f, 3.f);   // busy scenes are rarely silent before a hit
    const float typeQ  = 0.4f + 0.6f * std::min (1.f, b1 * 2.f);
    const float confQ  = 0.5f + 0.5f * s.confidence;
    const float clipQ  = f.peakDb > -0.5f ? 0.6f : 1.f;    // likely clipped
    const float truncQ = f.truncated ? 0.8f : 1.f;
    // almost all energy below 250 Hz with no sharp attack: usually wind or mic handling
    const float rumbleQ = 1.f - 0.6f * sig (f.bandRatio[0], 0.85f, 0.03f) * m.soft;
    s.quality = snrQ * isoQ * typeQ * confQ * clipQ * truncQ * rumbleQ;
}

std::string SoundClassifier::explain (const SliceFeatures& f) const
{
    const auto m = memberships (f);
    std::string out;
    auto add = [&] (const char* w) { if (! out.empty()) out += ", "; out += w; };

    if (m.veryShort > 0.5f) add ("very short"); else if (m.shortish > 0.5f) add ("short"); else if (m.longish > 0.5f) add ("long"); else add ("medium");
    if (m.low > 0.5f) add ("low"); else if (m.bright > 0.5f) add ("bright"); else if (m.dark > 0.5f) add ("dark"); else add ("mid");
    if (m.tonal > 0.5f) add ("pitched"); else if (m.noisy > 0.5f) add ("noisy");
    add (m.sharp > 0.5f ? "sharp attack" : "soft attack");
    return out;
}

} // namespace chopper
