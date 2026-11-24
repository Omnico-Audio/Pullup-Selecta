const RES={'1/4':840,'1/8':420,'1/8T':280,'1/16':210,'1/16T':140,'1/16Q':168,'1/16S':120,'1/32':105,'1/32T':70};
const RESLABEL={'1/4':'1/4','1/8':'1/8','1/8T':'1/8 triplet','1/16':'1/16','1/16T':'1/16 triplet','1/16Q':'1/16 quintuplet','1/16S':'1/16 septuplet','1/32':'1/32','1/32T':'1/32 triplet'};
const newStep=o=>Object.assign({v:100,acc:false,p:100,r:1,pitch:0,gate:100,cond:'',nudge:0,slice:null,locks:{}},o||{});
const emptyPat=()=>({len:16,rows:pads.map(()=>({res:'1/16',len:0,steps:{}}))});
const count=(P,r)=>{const row=P.rows[r];return row.len||Math.floor(P.len*210/RES[row.res])};
const PK={k:0,s:1,r:2,c:3,h:4,o:5,sh:6,p:7,v:8,ch:9,b:10,sb:11,k2:12,s2:13,p2:14,fx:15};
const HIT={X:{v:118,acc:true},x:{v:96},o:{v:46},'?':{v:85,p:50},R:{v:92,r:3},r:{v:78,r:2}};
const euclid=(k,n,rot)=>{let a='';for(let i=0;i<n;i++)a+=((i*k)%n)<k?'x':'-';rot=rot||0;return a.slice(rot)+a.slice(0,rot)};
function build(d){const P=emptyPat();P.len=d.len||16;
 for(const [key,val] of Object.entries(d.rows)){let str=val,o={};if(Array.isArray(val))[str,o]=val;if(o.euc)str=euclid(...o.euc);
  const row=P.rows[PK[key]];if(o.res)row.res=o.res;if(o.len)row.len=o.len;let hi=0;
  [...str].forEach((c,i)=>{const b=HIT[c];if(!b)return;const st=newStep(b);if(o.pitch)st.pitch=o.pitch[hi%o.pitch.length];if(o.slice)st.slice=o.slice[hi%o.slice.length];row.steps[i]=st;hi++})}
 return P}
const F4='X---X---X---X---',SHK='oxoxoxoxoxoxoxox';
const PRE=[
/* UK garage */
{n:'2-step garage',fam:'UK garage',o:'London, late 1990s',d:'The classic skip: no kick on beat 3, shuffled hats.',bpm:132,sw:.58,t:'syncopated, swung',rows:{k:'X---------x-----',s:'----X-------X---',r:'---x-------?----',c:'------------x---',h:'--x---xo--x---xr',sh:SHK,v:['------x--x----x-',{slice:[0,1,2]}],ch:'---x-------x----',b:['x--x----x--x----',{pitch:[0,0,3,-2]}],sb:'x---------x-----'}},
{n:'Speed garage',fam:'UK garage',o:'London, mid-1990s',d:'4x4 kick with offbeat donk bass.',bpm:135,sw:.55,t:'straight, offbeat',rows:{k:F4,s:'----x-------x---',c:'----o-------o---',o:'--x---x---x---x-',sh:SHK,b:['--x---x---x---x-',{pitch:[0,0,3,0]}],ch:'--------------?-',sb:'x-------x-------'}},
{n:'Bassline garage',fam:'UK garage',o:'Sheffield and Leeds, early 2000s',d:'Pitched bassline weaving round a 3-kick bar.',bpm:136,sw:.58,t:'syncopated, bass-led',rows:{k:'X-----x---x-----',s:'----X-------X---',c:'----x-------x---',r:'-------o-----o--',h:'o-x-o-x-o-x-o-x-',b:['x-xx--x-x-x--x-x',{pitch:[0,12,0,7,0,12,3,5]}]}},
{n:'4x4 garage',fam:'UK garage',o:'London, mid-1990s',d:'House pulse with garage swing and stabs.',bpm:130,sw:.55,t:'straight, swung',rows:{k:F4,s:'----X-------X---',o:'--x---x---x---x-',h:'-o-o-o-o-o-o-o-o',ch:'---x------x-----',sb:'x-------x-------'}},
{n:'Organ garage',fam:'UK garage',o:'New Jersey and London, mid-1990s',d:'Gospel organ riffs riding a 4x4.',bpm:128,sw:.56,t:'straight, melodic',rows:{k:F4,s:'----x-------x---',c:'----x-------x---',sh:SHK,o:'--x---x---x---x-',ch:['x--x--x---x--x--',{pitch:[0,0,0,5,0,0]}]}},
{n:'Future garage',fam:'UK garage',o:'London, late 2000s',d:'Moody and sparse, with displaced snares and vocal ghosts.',bpm:130,sw:.62,t:'broken, atmospheric',rows:{k:'X------?---x----',s:'------------X--o',s2:'-----o----------',h:'--o----o--?---o-',v:['----x---------x-',{slice:[2,3],pitch:[-5,-7]}],sb:'x------------x--'}},
{n:'3-step garage',fam:'UK garage',o:'UK producer term',d:'Galloping three-kick variant of 2-step.',bpm:136,sw:.57,t:'syncopated, rolling',rows:{k:'X-----x---x-----',s:'----X-------X---',h:'o-x-oxx-o-x-oxx-',b:['x-----x---x-----',{pitch:[0,0,-2]}]}},
{n:'UK funky',fam:'UK garage',o:'London, late 2000s',d:'Soca and Afro percussion over a broken kick.',bpm:130,sw:.57,t:'broken, percussive',rows:{k:'X-----x---x--x--',c:'----x------x-x--',r:'---x----x-----x-',p2:'x-ox-xo-x-ox-o--',p:'x--x--x---x--x--',sh:'xoxoxoxoxoxoxoxo'}},
{n:'Tribal garage',fam:'UK garage',o:'London, mid-2000s',d:'Layered hand drums and toms over a garage pulse.',bpm:130,sw:.56,t:'polyrhythmic, percussive',rows:{k:F4,s:'------------x---',p2:'x-ox-ox-x-ox-oxo',p:'x--x--x---x-----',sh:SHK}},
/* Minimal garage */
{n:'Minimal 2-step',fam:'Minimal garage',o:'Producer term',d:'Garage identity with only the essential hits.',bpm:132,sw:.59,t:'sparse, swung',rows:{k:'X---------x-----',s:'----X-------X---',h:'--x----o--x-----',r:'---------o------'}},
{n:'Skeletal garage',fam:'Minimal garage',o:'Producer term',d:'One backbeat, isolated ticks, lots of air.',bpm:130,sw:.6,t:'sparse, syncopated',rows:{k:'X---------x-----',s:'------------x---',h:'---x---------o--',r:'-------o--------'}},
{n:'Stripped-back 2-step',fam:'Minimal garage',o:'Producer term',d:'Reduced 2-step built on negative space.',bpm:132,sw:.58,t:'sparse',rows:{k:'X---------?-----',s:'----x-----------',h:'--x-------x-----'}},
{n:'One-kick minimal',fam:'Minimal garage',o:'Producer term (1-step)',d:'One kick sets the bar; the snare waits for beat 4.',bpm:130,sw:.58,t:'sparse, negative space',rows:{k:'X---------------',s:'------------x---',h:'--x--------x----',r:'-------o--------'}},
{n:'Minimal bassline',fam:'Minimal garage',o:'Producer term, after Sheffield bassline',d:'Bass carries the groove; drums pared right back.',bpm:136,sw:.56,t:'sparse, bass-led',rows:{k:'X-----x---x-----',s:'----x-------x---',h:'--o---o---o---o-',b:['x-x---x-x-x---x-',{pitch:[0,12,0,7,0,12]}]}},
{n:'Dub garage',fam:'Minimal garage',o:'Producer term',d:'Sub, space and a lone rim.',bpm:132,sw:.6,t:'sparse, dubwise',rows:{k:'X---------x-----',r:'------------x---',p:'-------o-------o',h:'--o-------------',sb:'x---------x-----'}},
{n:'Half-step garage',fam:'Minimal garage',o:'Producer term',d:'Half-time weight with garage hats.',bpm:136,sw:.56,t:'half-time, sparse',rows:{k:'X-------------x-',s:'--------X-------',h:'--x-------x-----',r:'------o---------'}},
{n:'Minimal future garage',fam:'Minimal garage',o:'Producer term',d:'Fragile fragments and long stretches of nothing.',bpm:128,sw:.62,t:'broken, sparse',rows:{k:'X-------------?-',s:'-------------o--',h:'---o------?-----',v:['--------x-------',{slice:[3],pitch:[-7]}]}},
{n:'Minimal UK funky',fam:'Minimal garage',o:'Producer term, after UK funky',d:'One hand drum does most of the talking.',bpm:130,sw:.57,t:'broken, sparse',rows:{k:'X-----x---------',c:'-----------x----',p2:'x--o--x---o--x--',h:'--x-------x-----'}},
/* House */
{n:'Chicago house',fam:'House',o:'Chicago, mid-1980s',d:'Four-on-the-floor, claps on 2 and 4, offbeat open hats.',bpm:124,sw:.54,t:'straight',rows:{k:F4,c:'----x-------x---',o:'--x---x---x---x-',sh:SHK}},
{n:'Deep house',fam:'House',o:'Chicago and New York, mid-1980s',d:'Warm, rolling and understated.',bpm:120,sw:.58,t:'straight, swung',rows:{k:F4,c:'----x-------x---',h:'--x---x---x---x-',sh:'-o-o-o-o-o-o-o-o',p2:'------o-------o-'}},
{n:'Soulful house',fam:'House',o:'New York and New Jersey, 1990s',d:'Gospel lift with tambourine-style shuffle.',bpm:124,sw:.56,t:'straight, expressive',rows:{k:F4,c:'----x-------x---',s:'----o-------o---',o:'--x---x---x---x-',sh:'xoxoxoxoxoxoxoxo'}},
{n:'Disco house',fam:'House',o:'US and Europe, late 1990s',d:'Octave bass and busy hats with disco lift.',bpm:122,sw:.55,t:'straight, driving',rows:{k:F4,s:'----x-------x---',h:'x-x-x-x-x-x-x-x-',o:'--x---x---x---x-',b:['x-x-x-x-x-x-x-x-',{pitch:[0,12]}]}},
{n:'French house',fam:'House',o:'Paris, mid-1990s',d:'Looped, compressed, filter-disco feel.',bpm:124,sw:.52,t:'straight, repetitive',rows:{k:F4,s:'----x-------x---',h:'x-x-x-x-x-x-x-x-',ch:['x--x--x-----x---',{pitch:[0,0,-2,0]}]}},
{n:'Deep tech',fam:'House',o:'UK, early 2010s',d:'Tight offbeats, rim ticks, single backbeat.',bpm:125,sw:.56,t:'straight, groove',rows:{k:F4,c:'------------x---',h:'--x---x---x---xo',r:'-x-----o--x-----',p:'---o------o-----'}},
{n:'Tech house',fam:'House',o:'London, mid-1990s',d:'Mechanical kick with syncopated toms.',bpm:126,sw:.54,t:'straight, syncopated',rows:{k:F4,c:'----x-------x---',h:'--x---x---x---x-',p2:'---x--x-------x-',sh:SHK}},
{n:'Afro house',fam:'House',o:'South Africa, 2000s',d:'Interlocking congas and a bell timeline.',bpm:120,sw:.56,t:'polyrhythmic, percussive',rows:{k:F4,c:'----x-------x---',p2:'x-ox--x-o-x-ox-o',p:'x-x-xx-x-x-x-xx-',sh:'xoxoxoxoxoxoxoxo'}},
{n:'Organic house',fam:'House',o:'Global, late 2010s',d:'Soft hand drums and loose, natural layers.',bpm:115,sw:.55,t:'straight, organic',rows:{k:F4,s:'------------o---',p2:'o--x--o---x--o--',p:'-o------o-------',sh:SHK}},
{n:'Piano house',fam:'House',o:'Italy and the UK, late 1980s',d:'Upbeat stabs, claps and open hats.',bpm:125,sw:.53,t:'straight, melodic',rows:{k:F4,c:'----x-------x---',o:'--x---x---x---x-',ch:['x--x--x---x--x--',{pitch:[0,0,5,5,3]}]}},
{n:'Acid house',fam:'House',o:'Chicago, 1987',d:'Hypnotic 16th bassline over a machine groove.',bpm:124,sw:.52,t:'straight, hypnotic',rows:{k:F4,c:'----x-------x---',h:'x-x-x-x-x-x-x-x-',p:'--x---x---x---x-',b:['xxoxx-xoxx-xox-x',{pitch:[0,0,12,0,3,0,0,12,5,0,7]}]}},
/* Minimal and micro */
{n:'Minimal house',fam:'Minimal and micro',o:'Germany, early 2000s',d:'Kick, a rim and two small accents.',bpm:124,sw:.55,t:'sparse, straight',rows:{k:F4,r:'------------x---',h:'--x-------x-----',p:'-------o------o-'}},
{n:'Microhouse',fam:'Minimal and micro',o:'Cologne and Frankfurt, late 1990s',d:'Clicks and tiny hats; no backbeat at all.',bpm:124,sw:.56,t:'micro-groove',rows:{k:F4,p:'--x----o---x---o',h:'------x-------x-'}},
{n:'Rominimal',fam:'Minimal and micro',o:'Bucharest, mid-2000s',d:'Hypnotic, loose and intricate; the snare rarely appears.',bpm:124,sw:.6,t:'hypnotic, swung',rows:{k:F4,h:'oxooxoxooxoxooxo',p2:'---o---x--o----x',p:'-o-----o---o----'}},
{n:'Minimal techno',fam:'Minimal and micro',o:'Detroit and Berlin, early 1990s',d:'Rigid kick, one repeating accent.',bpm:128,sw:.52,t:'mechanical, repetitive',rows:{k:F4,h:'--x---x---x---x-',p:'---x-------x----'}},
{n:'Dub techno',fam:'Minimal and micro',o:'Berlin, early 1990s',d:'Echoing chord stabs over a soft, steady kick.',bpm:120,sw:.52,t:'dubwise, spacious',rows:{k:F4,ch:'---x------x-----',h:'--o---o---o---o-'}},
/* Breaks */
{n:'Classic breakbeat',fam:'Breaks',o:'UK, early 1990s',d:'Funky break-style kick and ghosted snares.',bpm:130,sw:.54,t:'broken, funky',rows:{k:'x-x-------x--x--',s:'----X--o-o--X--o',h:'x-x-x-x-x-x-x-x-'}},
{n:'Breakbeat house',fam:'Breaks',o:'UK, late 1980s',d:'House backbeat with a broken kick.',bpm:126,sw:.55,t:'broken',rows:{k:'X------x--x-----',s:'----X-------X---',h:'--x--x-x--x--x-x'}},
{n:'Broken beat (bruk)',fam:'Breaks',o:'West London, late 1990s',d:'Displaced backbeat and jazzy ghost rims.',bpm:124,sw:.6,t:'broken, swung',rows:{k:'X-----x--x------',s:'-----x-------X--',r:'--o---o--o----o-',sh:SHK,p:'-------x-----x--'}},
{n:'Nu-breaks',fam:'Breaks',o:'UK, early 2000s',d:'Driving 16ths over a heavy broken kick.',bpm:132,sw:.52,t:'broken, driving',rows:{k:'X-x--x----x--x--',s:'----X-------X---',h:'xoxoxoxoxoxoxoxo'}},
{n:'Big beat',fam:'Breaks',o:'Brighton and London, mid-1990s',d:'Heavy backbeat with a rolled snare pickup.',bpm:112,sw:.53,t:'broken, aggressive',rows:{k:'X-x---x---x-x---',s:'----X-------X-RR',h:'x-x-x-x-x-x-x-x-'}},
{n:'Funk breaks',fam:'Breaks',o:'US funk records, late 1960s–70s',d:'Syncopated kick and plenty of ghost notes.',bpm:104,sw:.58,t:'swung, ghost groove',rows:{k:'X-x-------x-----',s:'----X--o-o--X--o',h:'xoxoxoxoxoxoxoxo'}},
{n:'Broken house',fam:'Breaks',o:'Producer term',d:'A straight bar answered by a broken one.',bpm:124,sw:.55,t:'broken, two-bar',len:32,rows:{k:'X---X---X---X---X-----x---x--x--',c:'----x-------x-------x-------x---',h:'--x---x---x---x---x--x-x---x--x-'}},
{n:'Half-time breaks',fam:'Breaks',o:'Producer term',d:'Slow-feeling backbeat at club tempo.',bpm:130,sw:.54,t:'half-time',rows:{k:'X---------x-----',s:'--------X-------',h:'x-x-x-x-x-x-x-x-'}},
/* Bass music */
{n:'Dubstep',fam:'Bass music',o:'South London (Croydon), early 2000s',d:'Half-time snare on beat 3 and heavy sub.',bpm:140,sw:.52,t:'half-time',rows:{k:'X---------x-----',s:'--------X-------',h:'--o---x---o---x-',sb:'x-----------x---'}},
{n:'UK bass',fam:'Bass music',o:'UK, late 2000s',d:'Garage, house and bass hybrid.',bpm:130,sw:.58,t:'syncopated, hybrid',rows:{k:'X-----x---x-----',s:'----X-------X---',h:'o-xo-x-o-xo-x-xo',p2:'--o-----o-----o-'}},
{n:'Bass house',fam:'Bass music',o:'UK, mid-2010s',d:'House drums under a bouncing bass.',bpm:126,sw:.53,t:'straight, bass-led',rows:{k:F4,s:'----x-------x---',h:'--x---x---x---x-',b:['--x---x-x-x---x-',{pitch:[0,0,3,0,-2]}]}},
{n:'Grime',fam:'Bass music',o:'East London, early 2000s',d:'Sparse kicks, snare on 3, fast hat rolls.',bpm:140,sw:.5,t:'sparse, aggressive',rows:{k:'X------x--x-----',s:'--------X-------',h:'x-x-x-x-x-x-xRx-',sb:'x------x--x-----'}},
{n:'UK drill',fam:'Bass music',o:'South London (Brixton), early 2010s',d:'Displaced snares, triplet hat rolls, sliding sub.',bpm:142,sw:.5,t:'half-time, triplet',rows:{k:'X------x--x---x-',s:'--------X----x--',h:['x--x--x--xRx--x--x--x-x-',{res:'1/16T'}],sb:['X------x--x---x-',{pitch:[0,0,-2,3]}]}},
{n:'Footwork',fam:'Bass music',o:'Chicago, late 2000s',d:'Rapid triplet hats and stuttered vocal chops.',bpm:160,sw:.5,t:'triplet, fragmented',rows:{k:'X--x--x---x--x--',s:'-------x----x---',h:['x-x-xx-x-x-xx-x-xx-x-x-x',{res:'1/16T'}],v:['x--x--x-------x-',{slice:[0,0,0,1]}]}},
{n:'Juke',fam:'Bass music',o:'Chicago, late 1990s',d:'Relentless kicks and chopped vocal loops.',bpm:160,sw:.5,t:'dense, chopped',rows:{k:'X--x--x--x--x-x-',c:'----x-------x---',h:'x-xxx-xxx-xxx-xx',v:['--x---x---x---x-',{slice:[0,1,0,2]}]}},
/* Jungle and DnB */
{n:'Jungle',fam:'Jungle and DnB',o:'London, early 1990s',d:'Amen-style chopped break with a roll.',bpm:165,sw:.52,t:'broken, ghost groove',rows:{k:'X-x-------xx----',s:'----X--o-o--X-Ro',h:'x-x-x-x-x-x-x-x-',sb:'x---------x-----'}},
{n:'Drum & bass',fam:'Jungle and DnB',o:'UK, mid-1990s',d:'Two-step kick and hard backbeat at speed.',bpm:174,sw:.5,t:'driving',rows:{k:'X---------x-----',s:'----X-------X---',h:'xoxoxoxoxoxoxoxo'}},
{n:'Liquid DnB',fam:'Jungle and DnB',o:'UK, early 2000s',d:'Smooth backbeat with soft ghost snares.',bpm:172,sw:.52,t:'flowing',rows:{k:'X---------x--o--',s:'----X-------X---',s2:'-------o------o-',h:'xoxoxoxoxoxoxoxo'}},
{n:'Halftime DnB',fam:'Jungle and DnB',o:'UK, mid-2010s',d:'DnB tempo, dubstep phrasing.',bpm:172,sw:.5,t:'half-time',rows:{k:'X------------x--',s:'--------X-------',h:'--o---o---o---o-'}},
{n:'Minimal jungle',fam:'Jungle and DnB',o:'Producer term',d:'Jungle reduced to a few break fragments.',bpm:165,sw:.52,t:'sparse, broken',rows:{k:'X---------x-----',s:'------------X--o',h:'-----o-------x--'}},
/* Global roots */
{n:'Son clave 3:2',fam:'Global roots',o:'Cuba',d:'Clave timeline over a house kick, with tumbao congas.',bpm:120,sw:.54,t:'timeline, syncopated',rows:{k:F4,p:'x--x--x---x-x---',p2:'----o--x----o-xx',sh:SHK}},
{n:'One-drop',fam:'Global roots',o:'Jamaica, mid-1970s',d:'Kick and rim land together on beat 3 only.',bpm:76,sw:.6,t:'sparse, half-time',rows:{k:'--------X-------',r:'--------x-------',h:'x-x-x-x-x-x-x-x-',sb:'--------x-------'}},
{n:'Steppers',fam:'Global roots',o:'Jamaica and the UK, late 1970s',d:'Kick on every beat, rim on 3.',bpm:76,sw:.58,t:'straight, dubwise',rows:{k:F4,r:'--------x-------',h:'--x---x---x---x-'}},
{n:'Dancehall dembow',fam:'Global roots',o:'Jamaica, early 1990s',d:'3+3+2 snare against a steady kick.',bpm:100,sw:.5,t:'syncopated',rows:{k:F4,s:'---x--x----x--x-',h:'x-x-x-x-x-x-x-x-'}},
{n:'Baile funk',fam:'Global roots',o:'Rio de Janeiro, late 1980s',d:'Tamborzão-style 3-3-4 percussion.',bpm:130,sw:.5,t:'syncopated, percussive',rows:{k:'X------x--x-----',c:'----x-------x---',p2:'x--x--x---x--x--'}},
{n:'Triplet shuffle',fam:'Global roots',o:'US blues and swing',d:'12/8 triplet hats over a straight kick.',bpm:118,sw:.5,t:'triplet, shuffle',rows:{k:F4,s:'----x-------x---',h:['x-xx-xx-xx-x',{res:'1/8T'}]}},
/* Experimental */
{n:'Euclidean garden',fam:'Experimental',o:'Godfried Toussaint, 2005 (algorithm)',d:'E(3,8), E(5,16) and E(7,16) spread evenly over a 4x4.',bpm:124,sw:.55,t:'Euclidean',rows:{k:F4,p:['',{euc:[3,8],res:'1/8'}],p2:['',{euc:[5,16,2]}],sh:['',{euc:[7,16]}],c:'------------x---'}},
{n:'Polymeter 16/15/13/11',fam:'Experimental',o:'Technique, common in minimal techno',d:'Each layer loops at its own length, so accents drift.',bpm:124,sw:.54,t:'polymetric, evolving',rows:{k:F4,s:'----x-------x---',h:['x-x-o-x-x-o-x-o',{len:15}],sh:['x-ox-o-x-ox-o',{len:13}],p:['x--o-x--o--',{len:11}]}},
{n:'Phase shift 16 vs 15',fam:'Experimental',o:'Steve Reich, 1960s',d:'One phrase on two pads, one step shorter on the second.',bpm:120,sw:.5,t:'phasing, evolving',rows:{k:F4,p:'x-x-xx-x-x-xx-x-',p2:['x-x-xx-x-x-xx-x',{len:15}]}},
{n:'Stochastic garage',fam:'Experimental',o:'Iannis Xenakis, 1950s (stochastic music)',d:'Fixed kick and snare; everything else rolls the dice.',bpm:132,sw:.58,t:'probability, generative',rows:{k:'X---------x-----',s:'----X-------X---',h:'?-x-?-x?-?x-?-x?',s2:'---?----?-----?-',p:'-?-----?---?----'}},
{n:'Ratchet garage',fam:'Experimental',o:'Technique, modular and Elektron sequencers',d:'2-step with rolls and stutters on the hats.',bpm:132,sw:.57,t:'ratchet',rows:{k:'X---------x-----',s:'----X-------X---',h:'x-R-x-r-x-R-x-rR'}},
{n:'Quintuplet hats',fam:'Experimental',o:'Technique',d:'Five-per-beat hats pulling against a 2-step.',bpm:132,sw:.5,t:'tuplet',rows:{k:'X---------x-----',s:'----X-------X---',h:['x-ox-x-ox-x-ox-x-oxo',{res:'1/16Q'}]}},
{n:'Septuplet fill',fam:'Experimental',o:'Technique',d:'Seven-per-beat hats that accelerate into a roll.',bpm:128,sw:.5,t:'tuplet, fill',rows:{k:F4,c:'----x-------x---',h:['x---x---x---x---x-x-xoxoxRxR',{res:'1/16S'}]}},
{n:'Silence as an event',fam:'Experimental',o:'Technique',d:'The final beat drops out entirely.',bpm:126,sw:.55,t:'negative space',rows:{k:'X---X---X-------',c:'----x-----------',h:'--x---x---x-----'}}
];
PRE.forEach(p=>{p.pat=build(p);let ev=0;p.pat.rows.forEach((row,r)=>{const rt=RES[row.res],steps=count(p.pat,r);let hits=0;for(const st of Object.values(row.steps))hits+=st.r||1;ev+=hits*(3360/rt)/steps});ev=Math.round(ev);p.D=ev<=2?0:ev<=5?1:ev<=8?2:ev<=12?3:ev<=20?4:5});
const DENS=['Near silent','Ultra sparse','Sparse','Moderate','Dense','Very dense'];
const byName=n=>clone(PRE.find(p=>p.n===n).pat);
const GROOVES=[{n:'Straight',sw:.5,vel:[1,1,1,1]},{n:'MPC60 54%',sw:.54,vel:[1,.9,1,.9]},{n:'MPC60 58%',sw:.58,vel:[1,.88,1,.88]},{n:'MPC60 62%',sw:.62,vel:[1,.86,1,.86]},{n:'MPC60 66%',sw:.66,vel:[1,.84,1,.84]},{n:'SP-1200 style',sw:.56,vel:[1,.8,.95,.85]},{n:'2-step light',sw:.57,vel:[1,.82,.95,.88]},{n:'2-step heavy',sw:.64,vel:[1,.75,.92,.8]},{n:'Speed garage',sw:.55,vel:[1,.85,1,.9]},{n:'Broken lilt',sw:.6,vel:[1,.7,.9,.95],late:[0,0,0,.08]},{n:'Preset swing',sw:.58,vel:[1,.86,.98,.88]}];

let pats=[byName('2-step garage'),byName('Speed garage'),byName('Bassline garage'),byName('UK funky'),emptyPat(),emptyPat(),emptyPat(),emptyPat()];
