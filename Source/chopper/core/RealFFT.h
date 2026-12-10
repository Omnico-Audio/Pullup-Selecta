#pragma once
//==============================================================================
//  Minimal real-input FFT (radix-2, N/2-point complex FFT + split).
//  Dependency-free so the core compiles anywhere. Inside JUCE you could swap
//  this for juce::dsp::FFT; the speed difference is small for 1-2k points.
//==============================================================================

#include <cmath>
#include <complex>
#include <vector>

namespace chopper
{

class RealFFT
{
public:
    explicit RealFFT (int fftSize) : n (fftSize), half (fftSize / 2)
    {
        // bit reversal table for the N/2 complex transform
        int bits = 0;
        while ((1 << bits) < half) ++bits;
        rev.resize ((size_t) half);
        for (int i = 0; i < half; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b)
                if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[(size_t) i] = r;
        }

        twHalf.resize ((size_t) half / 2 + 1);
        for (int k = 0; k <= half / 2; ++k)
            twHalf[(size_t) k] = std::polar (1.0, -2.0 * M_PI * k / half);

        twFull.resize ((size_t) half);
        for (int k = 0; k < half; ++k)
            twFull[(size_t) k] = std::polar (1.0, -2.0 * M_PI * k / n);

        buf.resize ((size_t) half);
    }

    int size() const noexcept { return n; }

    /** input: n real samples. output: n/2+1 power values |X[k]|^2. */
    void powerSpectrum (const float* input, float* power)
    {
        for (int i = 0; i < half; ++i)
            buf[(size_t) rev[(size_t) i]] = { (double) input[2 * i], (double) input[2 * i + 1] };

        // iterative radix-2 on N/2 points
        for (int len = 2; len <= half; len <<= 1)
        {
            const int step = half / len;
            for (int i = 0; i < half; i += len)
                for (int j = 0; j < len / 2; ++j)
                {
                    auto w = twHalf[(size_t) (j * step)];
                    auto u = buf[(size_t) (i + j)];
                    auto v = buf[(size_t) (i + j + len / 2)] * w;
                    buf[(size_t) (i + j)] = u + v;
                    buf[(size_t) (i + j + len / 2)] = u - v;
                }
        }

        // split into the real-input spectrum
        for (int k = 0; k <= half; ++k)
        {
            const auto zk  = buf[(size_t) (k % half)];
            const auto znk = std::conj (buf[(size_t) ((half - k) % half)]);
            const auto fe  = 0.5 * (zk + znk);
            const auto fo  = std::complex<double> (0, -0.5) * (zk - znk);
            const auto w   = (k < half) ? twFull[(size_t) k] : std::complex<double> (-1.0, 0.0);
            const auto X   = fe + w * fo;
            power[k] = (float) std::norm (X);
        }
    }

private:
    int n, half;
    std::vector<int> rev;
    std::vector<std::complex<double>> twHalf, twFull, buf;
};

} // namespace chopper
