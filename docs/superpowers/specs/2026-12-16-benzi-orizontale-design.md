# Benzi orizontale (widget-uri desktop) — design scurt

## Intenția
Banda orizontală trebuie să arate dintr-o privire cât de solicitat e PC-ul acum și dacă se încălzește.
Problemele de acum: GPU arată doar temperatura (nu încărcarea), CPU nu arată temperatura,
se vede un singur disc (partiția de sistem).

## Ce se schimbă (aprobat de utilizator)
- Fiecare componentă: **încărcarea = cifra mare**, **temperatura = a doua cifră**.
  Temperatura se colorează galben/roșu doar când e mare (CPU 80/90 °C, GPU 80/87 °C — pragurile existente).
- **Discuri:** toate partițiile, maximum 4, fiecare cu bara ei colorată după cât e de plină (85/95 %).
- **Consumul GPU (W)** trece în cardul GPU ca text mic; nu mai are plăcuță proprie.

### Bandă compactă (WM_BAR_MINI) — 5 plăcuțe, mai late
`[CPU 23% · 54°] [GPU 41% · 62°] [RAM 62% · 9.8/16 GB] [C ▮71 D ▮40 E ▮12] [↓ 2.1 MB/s ↑ 0.3]`

### Bandă cu carduri (WM_BAR_CARD) — 5 carduri
- CPU: 23 % + temperatura în dreapta, grafic de **încărcare** (H_CPU).
- GPU: 41 % + temperatura în dreapta, grafic de **încărcare** (H_GPU), consum W ca text mic.
- RAM: 62 % + folosit / total.
- Discuri: câte un rând pe partiție (literă, bară, procent).
- Rețea: ↓ / ↑.

## Abordări
- **Aleasă:** aceleași două benzi, conținut refăcut (încărcare + temperatură, toate discurile).
- Respinsă: plăcuță separată pentru fiecare disc — banda s-ar lăți necontrolat la 4+ partiții.
- Respinsă: bandă configurabilă de utilizator — mai mult de lucru decât cere problema.

## Lăsat constructorului
Dimensiunile exacte ale plăcuțelor; textul când un senzor lipsește („—”).
Panoul vertical și widget-urile separate nu se schimbă.
