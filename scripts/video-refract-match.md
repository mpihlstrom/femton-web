# Refract och trigondelning på Yellelk

Studien använder de 112 sparade källrutorna från Video Studio-körningen
`72901c73-c9d0-46e3-a67c-f775ff039c52`, centrerad kvadrat 512 × 512 vid
30 fps, från 6 till 9,743067 s. Sista provtiden är 9,7 s. Startmesh,
DIS-underlag, känslig tudelning, kortkantshygien, obegränsad tillväxt,
punktmodell och Consec är gemensamma. Ingen återkoppling från referensens
nodantal används under körning.

Kör från rotkatalogen. Setup kräver att den sparade körningen finns kvar.
Välj nya katalognamn om dessa försök redan finns.

```bash
run() { bash scripts/video-refract-match.sh "$@"; }
run setup
run replay observed 8 .75 6 off both
run observed-none observed 8 .75 6 off
run observed-65-0.75-25 observed 65 .75 25
run both observed 65 .75 25 mixed both
run observed-45-2-30 observed 45 2 30
run paired-45-2-30 paired 45 2 30
run star-45-2-30 star 45 2 30
export VIDEO_MERGE_SPEED=3
VIDEO_DECIMATE_COLOR=15 run j15-s3 paired 46 2 32
VIDEO_DECIMATE_COLOR=15 run jump-control paired 46 2 32 off
VIDEO_DECIMATE_MEAN=9 VIDEO_DECIMATE_ANGLE=15 run m9-s3 star 46 2 32
VIDEO_DECIMATE_MEAN=9 VIDEO_DECIMATE_ANGLE=15 run mean-control star 46 2 32 off
unset VIDEO_MERGE_SPEED
python3 scripts/video-refract-view.py observed-65-0.75-25 both observed-none observed-45-2-30 m9-s3 mean-control j15-s3 jump-control star-45-2-30 paired-45-2-30
```

Jämförelsen finns i `data/refract-match/index.html`. Varje katalog innehåller
bland annat en .qua per bildruta. `search.csv` omfattar även sökkörningar
som saknar renderade förhandsvisningar. Parametrarna för Refract är i
ordning längd, rörelsesprång och färgsprång. Tomt fält i studion för
färgsprånget använder meshens befintliga konturmarkering. En explicit
gräns använder det större av de två hörnavstånden.

MAE, RMSE och maxError i CSV gäller skillnaden i nodantal ruta för ruta.
`rgbFit` är medelvärdet av RGB RMSE efter optimering, `before` och
`transport` avser fel före respektive efter transport. Alla tre avser
övergångarna 1–111. `byColor` och `byMotion` kan överlappa.
Tudelning mäts separat i `mitosis`. Lika många delningar garanterar varken
lika många överlevande noder eller samma fördelning av noder i bilden.
Alla trösklar har valts på detta klipp. Resultaten säger inget om hur bra
samma värden fungerar för andra motiv.

## Resultat med samma decimering

Alla fyra varianter använder Prov mot data med toleranserna 120 och 2.
Trigondelning använder samma felgränser när den är aktiv. Refract använder
65 px, rörelsesprång 0,75 px per ruta och färgsprång 25.

| Variant | Medelnoder | Slutnoder | Refract | Trigondelningar | Tudelningar | RGB RMSE |
|---|---:|---:|---:|---:|---:|---:|
| Referens | 735,19 | 570 | 0 | 36 | 1 018 | 18,417 |
| Utan båda | 734,96 | 571 | 0 | 0 | 1 069 | 18,409 |
| Refract | 741,42 | 577 | 37 | 0 | 1 013 | 18,278 |
| Båda | 742,53 | 575 | 45 | 33 | 1 062 | 18,242 |

På detta klipp gav Refract och trigondelning var för sig snarlika nodkurvor
och bildfel. Även kontrollen utan båda låg nära referensen. Därför är det
svårt att avgöra hur mycket de ersätter varandra när tudelning är aktiv.
Ingreppen fördelades olika i tiden. Referensen gjorde 18 av 36 trigondelningar
redan i första övergången.
