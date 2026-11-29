# 13 — Stasjonært $^{109}\text{Ag}$ Mössbauer-tyngdegitter og 256-bits Schwarzschild-port (`v0.4`)

Denne spesifikasjonen modellerer en passiv, tyngdekraftskalibrert vitne- og horisontsluse uten flyttall, uten kvadratrøtter og uten divisjon. Alle størrelser behandles som eksakte heltall i deterministisk `L1`-programvare og syntetiserbar SystemVerilog RTL (`INSPIRED_BY != IMPLEMENTS != PROVES` — en programvare- og RTL-modell inspirert av stasjonær $^{109}\text{Ag}$ Mössbauer-spektroskopi og Schwarzschild-potensialet, ikke en eksperimentell kjernefysisk måling).

---

## 1. Stasjonært $^{109}\text{Ag}$ $10\;\mu\text{m}\text{-gitter}$ og kryssmultiplisert $3\sigma\text{-vitne}$

Overgangen på $88\text{ keV}$ i $^{109}\text{Ag}$ har naturlig linjebredde som svarer til omtrent $20\;\mu\text{m}$ vertikal høydeforskjell i Jordens tyngdefelt. Detektoren deles i $41$ faste vertikale striper med bredde $\delta Z = 10\;\mu\text{m}$ rundt senterindeks $i_0 = 20$:

1. **Overflytsikker 32-bits fotonsum og $3\sigma\text{-gulv}$:** Med rekylfri fraksjon $f_S = 1/20$ og absorpsjonsfraksjon $\epsilon = 4/5$ ($\epsilon f_S = 1/25$) krever $3\sigma\text{-signifikans}$ minst:
   $$N_\gamma = \sum_{i=0}^{40} C_i \ge (3 \cdot 25)^2 = 5\,625$$
2. **Kryssmultiplisert $3\sigma\text{-absorpsjonsdipp}$ mot Poisson-støy:** For å hindre at et tilfeldig fall på ett enkelt foton ($499$ mot kantfluks $C_\infty = 500$) forveksles med ekte kjerneabsorpsjon, kreves:
   $$C_\infty = \left\lfloor \frac{C_0 + C_{40}}{2} \right\rfloor > C_{\min}, \qquad (C_\infty - C_{\min})^2 \ge 9 \cdot C_\infty$$
   Er $N_\gamma < 5\,625$ eller $(C_\infty - C_{\min})^2 < 9 \cdot C_\infty$, avvises vitnet til **`HOLD` (`0x3C`)**.
3. **Bunnspenn, vingebalanse, Moreau-dødsone og avdriftskarantene:** Med første og siste minimumsstripe $i_{\mathrm{first}}, i_{\mathrm{last}}$, senter $i_c = \lfloor (i_{\mathrm{first}} + i_{\mathrm{last}}) / 2 \rfloor$, avvik $k = i_c - 20$ og dødsone $C = 1\text{ bin}$ ($\pm 10\;\mu\text{m}$):
   * **Døde detektorstriper / bred bunn ($i_{\mathrm{last}} - i_{\mathrm{first}} > 2$):** En bred, flat bunn eller dobbeltdipp rutes direkte til **`TRAP` (`0x5A`)** slik at døde detektorkanaler aldri kan utløse falsk `OPEN`.
   * **Stor vertikal avdrift ($\lvert k \rvert > 5$, $> 50\;\mu\text{m}$):** Rutes til **`TRAP` (`0x5A`)** for aktiv høydekompensasjon $\Delta Z$.
   * **Moderat avdrift ($1 < \lvert k \rvert \le 5$) eller skjev kantfluks ($(C_0 - C_{40})^2 > 36 \cdot C_\infty$):** Holdes trygt ved $0\text{ mV}$ i **`HOLD` (`0x3C`)**.
   * **Smal resonanskjerne ($i_{\mathrm{last}} - i_{\mathrm{first}} \le 2$, $(C_0 - C_{40})^2 \le 36 \cdot C_\infty$, $\lvert k \rvert \le 1$):** Eksakt nullrest i $K$.

---

## 2. Portabel 256-bits divisjonsfri Schwarzschild-rødforskyvningslås

Fra den eksakte Schwarzschild-relasjonen mellom sender ved radius $r_1$, mottaker ved radius $r_2$ og rasjonalt frekvensforhold $p / q$ ($p, q \in \mathbb{N}_{>0}$):

$$\left(\frac{E_2}{E_1}\right)^2 = \frac{1 - r_s / r_1}{1 - r_s / r_2} = \frac{r_2 (r_1 - r_s)}{r_1 (r_2 - r_s)}$$

1. **Horisont- og singularitetsvern:** Dersom $r_s + C_{\mathrm{hor}}$ renner over 64 bit, eller $r_1 \le r_s + C_{\mathrm{hor}}$, eller $r_2 \le r_s + C_{\mathrm{hor}}$, eller $p = 0 \lor q = 0$, utløses **`KILL` (`0x00`)** før noen divisjon eller singularitet kan oppstå.
2. **Eksakt 256-bits kryssmultiplikasjon uten 128-bits trunkering:** Fordi jordskala i nanometer ($R_\oplus \approx 6.371 \times 10^{15}\text{ nm} \approx 2^{52.5}$) paret med presise frekvensbrøker ($q \ge 10^{10}$) gir produkter over $2^{165} \gg 2^{128}$, evalueres både C11 (`kosmos_u256_t` i fire 64-bits lemmer uten kompilatorutvidelser) og SystemVerilog (`logic [255:0]`) i full **256-bits bredde**:
   $$\Delta_{256} = \bigl\lvert q^2 \cdot r_1 \cdot (r_2 - r_s) - p^2 \cdot r_2 \cdot (r_1 - r_s) \bigr\rvert \le \tau_{\mathrm{deadz}}$$

---

## 3. Samlet domsprioritet (`XOR == 0` mellom C11 og RTL)

| Tilstand | Betingelse | Dom |
| :--- | :--- | :--- |
| **Horisontbrudd** | $r_1 \le r_s + C_{\mathrm{hor}} \lor r_2 \le r_s + C_{\mathrm{hor}} \lor p = 0 \lor q = 0$ | **`KILL` (`0x00`)** |
| **Stor resonansavdrift** | $3\sigma\text{-vitne}$ gyldig og $\lvert k \rvert > 5$ | **`TRAP` (`0x5A`)** |
| **Umodent vitne eller rest $\neq 0$** | Manglende $3\sigma\text{-dipp}$, $1 < \lvert k \rvert \le 5$, $\Delta_{256} > \tau_{\mathrm{deadz}}$, eller manglende `Level 01`-vitne | **`HOLD` (`0x3C`)** |
| **Låst resonans og potensial** | Horisont klaret, $\Delta_{256} \le \tau_{\mathrm{deadz}}$, $3\sigma\text{-vitne}$ gyldig, $\lvert k \rvert \le 1$, og `Level 01`-vitne til stede | **`OPEN` (`0xA5`)** |
