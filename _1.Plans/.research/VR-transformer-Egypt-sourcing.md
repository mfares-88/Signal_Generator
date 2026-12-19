# VR output transformer: sourcing inside Egypt

Research date: 2026-12-16. Web only; nothing was verified in person.
Confidence marks: **[H]** the page was read directly; **[M]** seen in a search-engine snippet only; **[L]** an inference or general knowledge.

## Bottom line

- No Egyptian retailer with an online catalogue lists a 600 Ω : 600 Ω audio or line isolation transformer: not Triad, Bourns, Xicon, Hammond, Tamura, OEP or a generic EI-14 part. **[H for RAM and Makers; M for the rest]**
- The only 600:600 EI-14 listing priced in EGP is on **Fruugo Egypt**. Fruugo is a cross-border marketplace, so that part would be imported. **[M]**
- Ubuy Egypt is the same: its listings are imported. **[M]**
- What can be bought locally:
  - small 220 V mains transformers;
  - ferrite ring cores, for winding your own transformer;
  - two pulse or Ethernet transformers, neither suited to a VR signal.

## Finds

| # | Shop (local?) | Product | Specs listed | EGP | Stock | URL | Conf. |
|---|---|---|---|---|---|---|---|
| 1 | Fruugo Egypt (**import**, cross-border) | 100 pcs EI14 audio transformer 600:600 Ω 1:1 | 600:600 Ω, 1:1. No DCR, inductance or frequency limit given; typical EI-14 parts are rated about 300 Hz–3.4 kHz | 1,799 + 384 shipping | In stock (per snippet) | https://www.fruugo.eg/100pcs-ei14-audio-transformer-600600-ohm-11-ei14ei-14-high-efficiency-audio-isolation-transformers-for-transform/p-461603368 | M (page returned 403) |
| 2 | Ubuy Egypt (**import**) | Earthquake Sound GLI-200 RCA ground-loop isolator (contains a 600 Ω 1:1 transformer) | 600 Ω. No low-frequency limit given | not captured | listed | https://www.ubuy.com.eg/en/productuk/IP0ZU6L52-earthquake-sound | M |
| 3 | RAM Electronics (local) | "Pulse Transformer 1 to 1" | 1:1, PCB, 106 turns per coil, 0.28 mm wire. No core, inductance or DCR given | 30 | **Not available for sale** | https://www.ram-e-shop.com/shop/pulse-transformer-pulse-transformer-1-to-1-5821 | H |
| 4 | Makers Electronics (local) | H5007T SMD pulse transformer 1CT:1 | Ethernet magnetics, about 350 µH. Useless below about 10 kHz | 150 | In stock | https://makerselectronics.com/product/h5007t-pulse-transformer-smd/ | H (L for the suitability claim) |
| 5 | Makers Electronics (local) | 220 V mains step-downs: 3-0-3 V 100 mA (70), 6-0-6 V 300 mA (80), 9-0-9 V 300 mA (80), 12-0-12 V 300 mA (75), and 1 A versions (120) | Rated at 50 Hz. Bobbin and core unspecified | 65–260 | In stock | https://makerselectronics.com/product/transformer-220v-12v-0-12v-300ma/ (others in the same list) | H |
| 6 | RAM Electronics (local) | 220 V mains: 0-6, 0-9, 0-12, 6-0-6, 9-0-9 and 12-0-12 V, all 1 A | Rated at 50 Hz | 125 each | not shown | https://www.ram-e-shop.com/shop/tra-12012-1a-12-0-12-1a-transformer-5716 | H |
| 7 | Makers Electronics (local) | Ring ferrite core 27×14×11 mm (also 13×7.5×5 mm at 10 EGP; 33×16×11 mm at 50 EGP, out of stock) | Material "NiZn / MnZn", not specified. No AL value given | 40 | In stock | https://makerselectronics.com/product/ring-ferrite-core-27x14x11mm/ | H |

Searched with no relevant hit:
- Amazon.eg, Jumia and noon: only headphone or AUX "adapters" and amplifiers came up. **[M]**
- Free Electronics and Elmasry: no online catalogue page was found. **[M]**
- Future Electronics Egypt (store.fut-electronics.com): the site refused automated fetching (HTTP 429), so it was **not checked**. Check it manually. **[H that it was not checked]**

## Low-frequency caveat (applies to every part above)

A transformer can only carry so many volt-seconds: the voltage it can pass falls in step with frequency, V_max ∝ f.

Signal frequencies at cranking **[L, arithmetic]**:

| Signal | Engine speed | Frequency |
|---|---|---|
| 60-2 crank wheel | 150 rpm | about 150 Hz |
| 36-1 crank wheel | 100 rpm | about 60 Hz |
| Single-tooth cam (half speed) | 150 rpm | about 1.25 Hz |

What that means for each part:

- **600 Ω audio parts** (EI-14, Triad TY, Xicon 42TL) are rated from about 200–300 Hz. **[M from distributor listings]**
  - Tamura TTC-5029: 200 Hz–4 kHz.
  - Triad SP-70 and Hammond 107H: 300 Hz up.
  - Hammond 560G: 30 Hz–30 kHz. It is the only small 600 Ω part found with a usefully low limit, and it is not sold in Egypt.
  - At cranking speed, these parts saturate or attenuate the crank signal and **cannot pass a single-tooth cam signal** at all.
- **Mains transformers** are built for 50 Hz at the full rated voltage. Used 1:1 (for example, two identical windings, or a 12-0-12 V part driven on one half and taken from the other), they pass about 12 V × f/50 before saturating. That is 12 V at 50 Hz, 2.4 V at 10 Hz and 0.24 V at 1 Hz. This makes them the most cranking-friendly local option, but they are bulky and have high leakage inductance. **[L]**
- **Practical conclusion:**
  - A transformer can only ever cover crank VR at or above roughly 20–50 Hz.
  - Below that frequency, and for slow cam teeth, a DC-coupled or floating (isolated-supply) drive is needed. Alternatively, accept that the cam channel stays Hall, which is the current plan. **[L]**

## What to ask a shop in person (Bab El Louk / Abdel Aziz St.)

Ask for any of these, by name:
- "audio line transformer 600 ohm 1:1";
- "matching transformer" (ترانس ماتشينج);
- "telephone line transformer" (ترانس خط تليفون);
- "transistor radio output/driver transformer" (ترانس خرج / درايفر راديو).

For each candidate, ask for or measure:
1. **Turns ratio**: 1:1 or 1:2. Check it with a signal generator and a scope.
2. **Primary inductance**: want **≥ 1–5 H**. Low-frequency corner f ≈ R / (2πL); with R = 600 Ω, L = 5 H gives about 19 Hz.
3. **DC resistance of each winding**: lower is better; under about 100 Ω.
4. **Rated low-frequency limit**, in Hz.
5. **Insulation between windings**: separate bobbin sections, and at least 500 V isolation.
6. **Physical size**: a bigger core carries more volt-seconds, and so more voltage at low frequency.
7. For mains parts, a **dual-secondary** type (two equal windings), so it can be used 1:1 at low voltage.

Do-it-yourself fallback: wind a bifilar 1:1 on a local MnZn ferrite ring (item 7). AL is unknown, so measure L with an LCR meter. Aim for ≥ 1 H, which typically needs several hundred turns on a 27 mm high-µ ring. **[L]**
