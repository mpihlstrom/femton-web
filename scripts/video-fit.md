# Video Studio

Kör `npm run dev` och öppna `/video.html` på localhost. Den lokala utvecklingsservern kör optimeraren. En statisk kopia av sidan saknar den funktionaliteten. Förutom projektets vanliga Node-miljö behövs Linux eller WSL med bash, g++, OpenMP, FFmpeg inklusive ffprobe och libx264 samt Python 3 med NumPy och OpenCV (DIS).

Välj en egen video med **Browse** eller använd `data/yellelk.mp4` med **Example**. Videon kopieras lokalt till `.wasm-build/video-sources/` vid uppladdning. Den används för förhandsvisning och flera körningar. Kopior kan finnas kvar efter serverstopp. Ange start- och sluttid i sekunder eller använd tidslinjen och **Set start** respektive **Set end**. **Full frame** behåller hela bilden och avrundar kortsidan till jämnt pixelantal. **Center square** tar mittkvadraten. Både liggande och stående format stöds. Samplingen förutsätter kvadratiska källpixlar.

**Fit video** skriver till en ny katalog i `data/video-studio/`. Diskbehovet kan bli stort eftersom vi sparar PNG-serier och en mesh för varje ruta. Avbrutna jobb kan lämna delresultat. **Sample**, **Mesh** och **Edges** visar samma ruta i olika representationer. **Show splits** ritar en ring vid varje delning och ett streck till den första nya positionen. Efterföljande gradientsteg kan flytta noden ytterligare. Markeringar är enbart en del av inspektionsvyn. **Gallery** öppnar körningens fristående `index.html`.

## Ljushet och rörelse

Under **Tracking experiments** finns tre val som gäller från och med den andra rutan. Alla är avstängda i grundläget. Första meshens optimering, det optiska flödet och renderingen är samma i alla varianter.

**Luma weight** p anges som 0–95 procent. Vi använder Y′ = 0,2126 R′ + 0,7152 G′ + 0,0722 B′ på bildens kodade RGB-värden. Detta är en approximation av ljushet. Vi behåller RGB-interpolation och beräknar felet efter att alla trianglars bidrag till pixeln summerats. Målfunktionen per pixel är `(1−p) · medel(ΔRGB²) + p · (ΔY′)²`, där p räknas som andel. Ett grått fel kostar lika mycket vid alla vikter. Färgregressionen tar hänsyn till kopplingen mellan kanaler i den kvadratiska formen. Samma mått används i positionsgradienten, felbedömningen av lokala ingrepp och visuell förändringskostnad. Refracts inledande geometriska urval använder fortfarande RGB-språng och normalvinkel.

**Allow flips during correction** låter en nod korsa en motstående kant i ett korrigeringssteg. Vi förutser färgöverföringen i Consec genom att interpolera färgen vid kontakt på den bevarade sidan och mäter båda nya trianglarna tillsammans med resten av nodens stjärna. Vid godkänt steg används Consec och vi uppdaterar residualen från den faktiska nya trianguleringen. Flera samtidiga korsningar och träffar på hörn avvisas. Den vanliga optiska transportens flippar påverkas inte av valet.

**Extra step** gör ett extra positionssteg efter transport och eventuell decimering men före ny färgregression. **Gradient** använder den vanliga positionsgradienten med radie 1,5 px. **Contrast transport** använder ett lokalt, entropiregulariserat obalanserat transportproblem mellan ljushetskontraster i den transporterade meshens pixelmedelvärden och källbilden. Det är en approximation av kontrastfördelningen via bildgradienter. Vi använder inte en exakt kontinuerlig integral över meshkanterna.

Vi samlar gradientmagnitud över 0,015 i 4 × 4-celler med tyngdpunkt och riktad medelgradient. Kostnad är kvadrerat avstånd i pixlar plus 12 gånger kvadrerad skillnad mellan riktningsvektorerna. Inom 12 px kör vi 20 Sinkhorn-iterationer med entropiparameter 4 och masskostnad 25. Transportplanens medelrörelser projiceras på nodernas integrerade barycentriska basfunktioner. Vi prövar högst 130 noder med högst 1,5 px per nod, samma gränser som i gradientkontrollen. Varje accepterat steg måste minska optimeringsfelet tillräckligt för att täcka förändringskostnaden. Det garanterar inte en förbättring över en hel sekvens.

I `track.csv` följer `prev_rmse`, `advected_rmse` och `final_rmse` den valda vikten. Vid ett extrasteg innefattar `advected_rmse` även detta steg. Jämför olika vikter med `rgb_rmse` och `luma_rmse`, som mäts på samma sätt i alla körningar. `correction_flips` räknar gradientens flippar inklusive eventuellt extra gradientsteg. `transport_flips` och `transport_moves` avser bara kontrasttransporten. `transport_gain` är minskningen av viktad kvadratsumma för valt extrasteg. I `transport.csv` är koordinater och rörelser i samplingspixlar från övre vänstra hörnet. Accepterade steg visar faktisk förflyttning, avvisade visar ursprungligt förslag.

### Global histogramtransport med projektioner

De tre **Sliced**-lägena under **Extra step** utgår från den levande meshen efter flödesförflyttning och eventuell decimering. Målet är nästa samplade rasterbild. Båda använder Y′ även när färgfelet mäts i RGB. Slå på **Allow flips during correction** för att tillåta kinetiska flippar under försöken.

För varje riktning bygger vi två histogram med en samplingspixels bredd per klass. Vi projicerar den affina ljushetsytan direkt. Inom en triangel är tätheten gradientens längd. De linjärt varierande sprången över innerkanterna bidrar med sitt absolutvärde per längdenhet. Barycentriska moment integreras över varje projektionsremsa. För kanterna delar vi även upp vid teckenbyten. På målsidan använder vi längden av den diskreta ljushetsgradienten vid varje pixel och fördelar massan linjärt på två intilliggande klasser. Det finns ingen lokal sökradie. En tom kontrastfördelning ger noll rörelse.

Efter normalisering matchas kvantiler i stigande ordning med delning av klassernas massa. Medelrörelsen per klass förs tillbaka till noderna via de barycentriska momenten. Vi använder 16 jämnt fördelade riktningar med en fast vinkelförskjutning för reproducerbarhet.

- **Sliced · simultaneous** samlar alla projektioner innan någon nod flyttas. Rörelsefältet är två gånger medelvärdet av de återprojicerade vektorerna.
- **Sliced · sequential** flyttar noderna efter varje riktning med faktorn 2/16. Den förändrade geometrin och dess aktuella färger projiceras på nytt inför nästa riktning.
- **Sliced · weighted** beräknar ett gemensamt tal mellan 0 och 1 per projektionsriktning. Åtta koordinatsvep minimerar en lokal kvadratisk approximation av bildfelet för kombinationen av samtliga riktningsfält. Varje riktning har samma vikt över hela meshen.

Consec utför rörelserna i delsteg på högst 1,5 px. Geometrin kontrolleras för varje rörelse. Bildfelet avgör om hela transporten behålls först när alla riktningar är klara. Vi prövar faktor 1, 1/4, 1/16 och 1/64 från samma utgångsläge och stannar vid första förbättring. Avvisade försök återställer nodpositioner, ingångskanter, tvillingar, färger, vikter och övrigt tillstånd som ändras av flipparna. Sedan fortsätter den vanliga optimeringen.

I `sliced.csv` finns bildfel före och efter varje försök, skalfaktor, antal flippar och beslut. I `transport.csv` loggas avvisade fullsteg med 0 och godkända förflyttningar med 1. `VIDEO_SLICED_PREVIEW=1` sparar dessutom meshens pixelmedelvärden före och efter fullsteg som PPM, även vid avslag. Detta är diagnostik före färgoptimering. De vanliga PNG-bilderna kommer från de slutliga meshfilerna.

```bash
for mode in 3 4 5; do
  VIDEO_SLICED_PREVIEW=1 bash scripts/fit-video.sh data/yellelk.mp4 "data/sliced-$mode" 512 512 500 30 5.2 1.5 square 0 0 2 20 0 1 "$mode"
done
```

I de två klippen nedan avvisades alla 44 steg för både samtidig och sekventiell transport. Slutliga .qua-filer var bitidentiska med RGB + flippar utan extra korrigering. Viktade riktningar gav 25 respektive 37 godkända steg och slutligt RGB-RMSE 16,709 respektive 10,934. På en förflyttad rektangel med nollställt optiskt flöde gick felet från 56,34 till 42,76 i det samtidiga steget och 45,64 i det sekventiella. Den lokala jämförelsesidan `data/sliced.html` visar även de avvisade försöken. `scripts/video-sliced-study.py` bygger sidan från de sparade körningarna och deras PNG-konverterade förhandsbilder.

### Jämförelse på två klipp

Yellelk samplades från 5,2 s i 512 × 512 och Yellbighorn från 0 s i 480 × 270. Samtliga körningar omfattar 45 rutor vid 30 fps med 500 noder, Flow + image, 20 tillfälliga noder och 0 % färgbevarande. Tabellen visar medelvärdet av RGB-RMSE och ljushets-RMSE för 44 steg. Startmeshen är identisk inom respektive klipp. Små skillnader mellan dessa korta sekvenser bör tolkas försiktigt.

| Variant | Yellelk RGB / Y′ | Yellbighorn RGB / Y′ |
|---|---:|---:|
| Referens | 16,991 / 16,709 | 10,937 / 10,899 |
| 75 % ljushet | 16,874 / 16,567 | 10,940 / 10,900 |
| 75 % ljushet + flippar | 16,814 / 16,499 | 10,940 / 10,900 |
| 75 % ljushet + flippar + kontrasttransport | 16,873 / 16,566 | 10,906 / 10,866 |
| RGB + flippar | 16,819 / 16,543 | 10,937 / 10,899 |
| RGB + flippar + extra gradient | 16,707 / 16,430 | 10,868 / 10,831 |
| RGB + flippar + kontrasttransport | 16,583 / 16,309 | 10,901 / 10,865 |

Körningarna ligger lokalt i `data/light-*/`. `python3 scripts/video-motion-study.py` bygger om `data/light.html` från de 18 körningarna. Exempel för RGB med flippar och kontrasttransport följer nedan.

```bash
bash scripts/fit-video.sh data/yellelk.mp4 data/ny-transport 512 512 500 30 5.2 1.5 square 0 0 2 20 0 1 2
```

## Refract före rörelse

**Off** är förval. **Flow** och **Flow + image** lägger en del av omfördelningen före Consec-transporten. Vi jämför flödet vid kantens mittpunkt med medelrörelsen hos dess ändpunkter. Ändpunkterna har samma randdämpning och regularisering som vid transporten. Avvikelsens längd i pixlar multipliceras med kantens kontinuerliga styrka S enligt avsnittet om konturstyrka. Senare delningar styrs av bildfel och kostnaden för visuell förändring.

Vi prövar inre kanter från 8 px med minst 0,25 px förutsagd avvikelse och produkt minst 0,1. Den flyttade fyrhörningen måste rymma den böjda kanten med positiva delareor. De mest lovande förslagen utvärderas genom att projicera båda trianglarna och jämföra rak och böjd kant vid oförändrade färger. Beräkningen använder pixelmedelvärden inom fyrhörningen. På yttergränsen ingår endast den täckta delen av pixeln.

- **Flow** rangordnar efter avvikelse gånger S. Den förutsagda kvadrerade visuella förändringen måste överstiga kollapsens kvadrerade förändring med 0,05. Förändringens riktning relativt målbilden påverkar inte urvalet.
- **Flow + image** multiplicerar poängen med den positiva förutsagda minskningen av bildfelet. Denna minskning måste täcka kollapskostnaden och samma marginal.
- **Flow + image · half early** begränsar den tidiga fasen till halva budgeten avrundad nedåt när tillfällig expansion är avstängd. Med expansion har de sena bytena redan egen budget.
- **Divergence · midpoint** och **Divergence · along edge** använder samma budgetdelning. Under första halvan av de sena försöken viktar vi kandidaternas felpoäng med positiv divergens i kvadrat plus ett golv (0,002 respektive 0,0003). Vi uppskattar föregående position genom att subtrahera flödet, mäter utåtflöde med tre prover per sida av en 16 × 16 px kvadrat och begränsar divergensen till [0, 0,20] per bildruta. Mittpunktsläget provar den vanliga mittpunkten. Kantläget söker högsta värdet längs kanten i upp till 47 provpunkter och tillåter även delning utan sidoförflyttning. Båda kräver fortsatt bildvinst för delning och kollaps tillsammans. `opening` i births.csv markerar en delning från denna prioritering.

#### Temporal · triangle split

Läge 6 ersätter den tidiga kantdelningen med `Complex::split`. Det delar en trigon i tre och interpolerar hörnfärgen barycentriskt på den nya noden före Consec-transporten. Vi provar tyngdpunkten och ett inre barycentriskt rutnät. För flödet (u, v) uppskattar vi derivatorna över 12 px med tre prover per sida. Med D = uₓ + vᵧ blir signalen

    max(D, 0) + 0,45 hypot(uₓ − vᵧ, uᵧ + vₓ) + 0,2 max(−D, 0)

Skjuvtermen fångar även rörelse längs en gräns. Ren translation och stel rotation ger noll. På varje bildpar kräver vi minst 0,045 och klipper signalen vid 0,28. Vi multiplicerar med avståndet till närmaste hörn (4–24 px, kortare avstånd utesluts) och roten ur den minsta barycentriska vikten. Ingen RGB-vinst krävs för den tidiga delningen. Utan tillfällig expansion används högst halva bytesbudgeten och varje delning paras med en billig kollaps. Med expansion konkurrerar noderna efter rörelsen i den vanliga decimeringen. Senare delningar, färganpassning och diagonalbyten använder fortfarande bildfelet.

I `births.csv` har dessa delningar metod `temporal` och tomma kantmått. Positionerna avser ögonblicken före och efter flödesförflyttningen. De säger inget om nodens fortsatta livslängd.

Bruskontroll med 320 noder på 256 × 192 px, 31 rutor. En cirkel med radie 45 px flyttas 3 px åt höger per ruta över ett oberoende brusfält med samma fördelning. Alla 30 tidiga trigondelningar låg inom 8 px från den kända randen före transport. Medianavståndet var 1,63 px. I de sista 15 exporterade mesharna låg i snitt 35,8 noder inom samma avstånd, jämfört med 34,0 för Half early. Den kända cirkeln används bara för utvärderingen.

#### Temporal · motion contours

Läge 7 behåller trigondelningen. **Affine RGB + velocity** (argument 22, 1 i studions förval, 0 i äldre körningar och som CLI-förval) ger varje trigon tre oberoende hörnvärden av (R,G,B,vx,vy). Alla fem interpoleras barycentriskt och kan ha språng över en gemensam kant. Färgfelet beräknas på pixelmedelvärden. Hastighetsfelet integreras över pixelöverlapp med konstant observerat flöde per pixel. De två hastighetskomponenterna löses med samma massmatris per trigon. Vid transport får noden hörnhastigheternas vinkelviktade medel, med befintlig dämpning nära bildgränsen. Delningar och Consec överför hörnvärden på respektive sida. Den nya rörelseanpassningen får ändra dessa värden när geometrin ändras.

Med alternativet avstängt transporteras noden med lokalt samplat flöde och vi passar en konstant hastighetsvektor per trigon. Före transporten används framåtflödet, efter transporten det teckenvända bakåtflödet uppskattat separat på målbilden. Medelhastigheten viktas med pixelöverlapp. Det extra felet är summan av kvadrerade avvikelser från den anpassade modellen över trigonens area, gånger 0,15 för positionssteg, delningar och kollapser. Vikten är experimentell och hastighet mäts i pixlar per bildruta. Ändrad upplösning eller fps påverkar därför balansen mot RGB i intervallet 0–1.

Vid en kant använder positionsgradienten skillnaden mellan de två sidornas kvadrerade flödesfel. Ordinarie positionssteg, diagonalbyten, sena delningar och val av kollaps tar hänsyn till det ompassade rörelsefelet. Vi testar högst 420 diagonaler och accepterar högst 60 per ruta, tidigare 145 och 18. Valfritt extrasteg före den ordinarie optimeringen och stoppvillkoret använder fortfarande bildfelet. Fältet skattas på nytt för varje bildpar. Det finns ingen långtidsmodell av objekt.

Fliken **Motion** visar hastighetssprång som orange linjer. För affina trigoner beräknas RMS av skillnadsvektorn längs hela kanten. Då lagras även de tre hörnhastigheterna sist i `velocity.csv`. De ritas från 0,1 px/ruta och når full styrka vid 2 px/ruta. `velocity.csv` innehåller trigonens tre hörn i bildkoordinater, vx och vy (positivt nedåt för vy), samt oviktat kvadratiskt restfel integrerat över trigonens area. Första rutan saknar inkommande rörelse. Attributet sparas separat från oförändrade `.qua`-filer.

För bruscirkeln kan vi jämföra samma initiala mesh och samma högre gräns för diagonalbyten med rörelsevikt 0 respektive 0,15. Kör efter en Video Studio-körning som byggt de aktuella C++-programmen. Välj nya utdatakataloger.

```bash
python3 scripts/video-contour-test.py --generate data/circle-fit
python3 scripts/video-input.py data/circle-fit
bin="$PWD/.wasm-build/fit"
(cd data/circle-fit && "$bin/video-start" > initial.log)
mkdir -p data/circle-control/qua
cp data/circle-fit/{params.txt,frames.bin,initial.qua} data/circle-control/
(cd data/circle-control && VIDEO_VELOCITY_CONTROL=1 OMP_NUM_THREADS=1 "$bin/video-track" > track.csv)
(cd data/circle-fit && OMP_NUM_THREADS=1 "$bin/video-track" > track.csv)
python3 scripts/video-contour-test.py data/circle-control data/circle-fit
```

Vid 360 jämnt fördelade punkter per cirkel, 30 rutor, räknas täckning om en inre kant ligger inom 2 px och avviker högst 20° från tangenten. Täckningen gick från 29,7 % till 69,8 %. Med krav på minst ett hastighetssprång över 0,75 px/ruta gick den från 26,3 % till 55,9 %. Måttet straffar inte extra konturer på andra platser.

#### Rörelsens roll vid diagonalbyten

På varje prövat par beräknas bildkostnaden som förändring i kvadratiskt bildfel plus 0,24 gånger kvadratisk ändring av den renderade ytan. RGB-felen summeras. Vi räknar rörelsevinsten g som det integrerade kvadratiska hastighetsfelet före minus efter ompassning på den nya diagonalen. Med fyrhörningens area A och brusgräns f blir bidraget till kostnaden `−w · sign(g) · max(0, |g| − A f²)`. **Motion vote weight** w (argument 23, 0–10, förval 0,15) styr bara beslutet vid fria diagonalbyten. Kandidaternas prioritering i blandläget behåller vikten 0,15. Summan måste vara mindre än −0,035, eller −0,002 när gamla diagonalen är mer än 1,8 gånger så lång som den nya. Kraven på giltig geometri gäller alltid. Om temporal koherens är aktiv används det förskjutna bildmålet.

**Motion veto** (argument 24, förval 0) blockerar dessutom bytet när g < −A f². Med vikt noll och veto får bilden föreslå byten som rörelsen bara kan stoppa. Med positiv vikt kan rörelsen också driva igenom byten.

**Skip unchanged regions** (argument 25, förval 0) testar exakt likhet mellan samplade RGB-värden i två följande rutor. Färgsteg och tidiga delningar kräver en ändrad pixel i trigonen. Diagonaler kräver en sådan pixel i paret och nodsteg i nodens stjärna. Angränsande oförändrade ytor kan alltså beröras. Vid tillfällig expansion prioriteras aktiva noder för kollaps men nodbudgeten måste alltid återställas. Kompressionsbrus kan göra nästan hela bilden aktiv.

För konstant hastighet per trigon i en konvex fyrhörning finns en likvärdig tolkning av rörelsetermen. Sätt A och B till trigonernas areor och u och v till deras medelhastigheter. Den totala variationen kring fyrhörningens gemensamma medel är konstant vid diagonalbytet. Den delas upp i variation inom trigonerna och variation mellan dem. Därför är den oviktade rörelsevinsten precis ökningen av

    A B / (A + B) · ‖u − v‖²

Detta fångar bland annat skjuvning, kompression och separation. Tecknet på divergensen ingår inte. En jämn hastighetsgradient kan också ge utslag. Positiv divergens har särskild vikt vid de tidiga trigondelningarna.

I `track.csv` räknar `diagonal_trials` de prövade paren. `motion_enabled` räknar godkända byten som bildkostnaden ensam hade stoppat. Av dessa anger `motion_image_worse` hur många som ökade själva bildfelet. `motion_vetoed` räknar byten där rörelsekostnaden stoppade ett bildmässigt godkänt förslag. Jämförelsen gäller exakt samma kandidat i samma mesh. Rörelse påverkar dessutom kandidatordningen. De kinetiska Consec-flipparna räknas separat.

#### Motion only · KDDT

I läge 7 väljer **Diagonal rule** vilken kostnad som styr ordningen och beslutet vid fria diagonalbyten. Argument 20 till `fit-video.sh` är 0 för bild och rörelse (förval) och 1 för enbart rörelse. Den senare varianten rangordnar med trigonernas rörelsefel och samma geometriska faktorer som förut. För varje prövat giltigt par godkänns ett byte om det integrerade kvadratiska hastighetsfelet minskar med mer än 10⁻⁹ gånger max(1, tidigare fel). Färgkostnaden beräknas för loggen och färgerna anpassas, men ingen bildkostnad eller formbonus ingår i beslutet. Gränserna 420 försök, 60 byten och högst ett byte per trigon under passet kvarstår. Consec samt optimering av positioner, delningar och kollapser är oförändrade.

**KDDT floor** (argument 21, 0,05 i studion och 0 i CLI) gäller båda reglerna. Vid ren KDDT gäller ett hårt villkor. Förbättringen i integrerat kvadratiskt rörelsefel måste också överstiga fyrhörningens area gånger tröskeln i kvadrat. Enheten är px/ruta. Tröskeln gäller vinsten av att byta diagonal, inte den absoluta hastigheten. Vid högre fps eller ändrad upplösning kan den behöva justeras.

På bruscirkeln räknade vi en flip som avlägsen om hela fyrhörningen låg mer än 12 px från båda cirkelskivorna före och efter rörelsen. Med DIS och tröskeln 0 var 700 av 1 767 diagonalbyten avlägsna. Med 0,05 blev det 0 av 414. Med cirkelns kända rörelse (3 px åt höger i respektive skiva och 0 utanför) och tröskeln 0 blev det 0 av 357. I ett separat försök fick varje trigon en affin hastighet för rangordning och diagonalbeslut. Vi minimerade det integrerade kvadratiska felet mot det pixelvis konstanta flödet. Utan tröskel var 552 av 1 643 byten avlägsna. Den lokala jämförelsen finns i `data/flip-noise.html`.

I `data/kddt.html` jämförs samma startmesh, 1× tidig budget, ingen tillfällig expansion och 0 % temporal koherens. Ren KDDT gav 1 767 diagonalbyten i bruscirkeln mot 362 för den blandade regeln. Andelen av randen som täcktes inom 2 px och 20° steg från 69,8 till 75,8 %. Med krav på ett hastighetssprång över 0,75 px/ruta sjönk den från 55,9 till 44,3 %. Yellelk nådde 60 byten i samtliga 201 övergångar med ren KDDT. Resultaten gäller en begränsad sökning. Jämförelsesidan byggs med `python3 scripts/video-kddt.py` från de lokala försökskatalogerna, efter `video-coherence.py` och den tidigare jämförelsen av rörelsekonturer.

#### Temporal koherens och delningsbudget

Två reglage i läge 7. Standardvärdena behåller tidigare beteende.

* **Early split budget** (1–4×, förval 1×) ökar antalet tillåtna trigondelningar före rörelsen. Varje lyckad delning kräver en kollaps. Vid tillfällig expansion styr **Temporary nodes** budgeten i stället. Den sena omfördelningen räknar en grupp om upp till vald multiplikator som ett tidigt byte.
* **Temporal coherence** (0–90 %, förval 0) styr avvägningen mellan bildfelet nu och förändringen av bildfelet längs rörelsebanor. Sätt e = meshens pixelmedelvärde minus källbildens pixel och p = förra rutans fel vid motsvarande position. Med andelen c blir förlusten på giltiga spår (1−c)‖e‖² + c‖e−p‖². Den har samma minimum som ‖e−cp‖². Vi flyttar därför optimerarens färgmål med cp och återställer originalet för rapportering. Ett stabilt fel kan leva kvar länge vid höga värden.

Spår som lämnar bildytan eller har större avvikelse än 1 px mellan framåt- och bakåtflöde får vanlig bildförlust och räknas bort ur förändringsmåttet. **Change RMSE** är RMS av e−p i RGB på giltiga spår. I `track.csv` finns `change_rmse` och täckningsgraden `track_fraction`. Det första värdet saknas när inga spår finns. En konstant färgavvikelse längs en bana ger noll förändringsfel. Måttet behöver därför läsas tillsammans med RGB-felet och visuell granskning av rörelsekanterna.

För oberoende kontroll av exporterade filer mäter `python3 scripts/video-coherence.py KATALOG` på återskalade renderingar. Återskapa vid behov `frames.bin` med `python3 scripts/video-input.py KATALOG`. Med `--circle` används den syntetiska cirkelns exakta förflyttning och nyexponerad bakgrund utesluts. Därför kan värdena avvika från appens flödesbaserade mätning. För cirkeln rapporterar `video-contour-test.py` även hur stor andel av randens vinklar som har täckning i två på varandra följande rutor. Kantidentiteten får ändras.

#### Yellelk med 1 500 noder

Samma initiala mesh vid 3 s, 512 × 512, 30 fps, RGB, korrigeringsflippar, inga tillfälliga noder, inget extrasteg. Lokalt mått är medelvärdet av RGB-RMSE per ruta i utsnittet x = [180, 220), y = [240, 310) från övre vänstra hörnet, rutor 135–170 inklusive. Vi skalade ned de exporterade meshbilderna med areamedelvärde. Globalt mått är medelvärdet av rgb_rmse i track.csv över alla 202 rutor.

| Refract | Globalt | Lokalt | Nya noder i utsnittet |
|---|---:|---:|---:|
| Flow + image | 18,29 | 29,44 | 8 |
| Half early | 16,18 | 23,55 | 19 |
| Divergence · midpoint | 16,45 | 24,37 | 10 |
| Divergence · along edge | 16,34 | 25,52 | 12 |
| Temporal · triangle split | 16,54 | 25,97 | 17 |
| Temporal · motion contours | 18,85 | 25,99 | 9 |

Nodantalet i sista kolumnen avser registrerade delningar med målpunkt i utsnittet under de 36 rutorna. Lokalt färgfel mäter även detaljer på husvagnen och säger bara indirekt hur väl siluetten separeras.


Varje tidig delning paras med en billig kollaps som återanvänder befintliga färger. Vi gör en grupp lokalt åtskilda ingrepp på föregående mesh. Femtons kantdelning interpolerar mittpunktsfärgen separat på vardera sidan. Positionen avrundas till meshens heltalsgitter. Noden följer därefter det vanliga flödet med Consec. Tidiga byten räknas av från den rörelseberoende budgeten för senare byten. Det finns ingen skyddstid efter transporten. En ny nod kan väljas för kollaps redan under samma bildsteg.

I `births.csv` skiljer `method` på `flow` och `fit`. För en tidig delning mäts `actual_gain` direkt efter transporten före regression. Vi håller övriga positioner och alla färger fasta och beräknar hur mycket det kvadrerade pixelfelet skulle öka om den nya noden flyttades tillbaka till den transporterade kantens mittpunkt. Positivt värde betyder att böjningen hjälpte. Tomt fält betyder att jämförelsen skulle ge en degenererad eller inverterad triangel. Efter en flip kan grannskapet ha förändrats. Detta lokala test mäter därför en positionsändring i den aktuella topologin. Det mäter varken effekten av att utelämna hela nodbytet eller totalvinst för klippet. `collapse_cost` mäts separat före rörelsen. `actual_bend` och `predicted_bend` är avstånd i samplingspixlar.

För en jämförelse med identisk startmesh och identiska källrutor kan man köra följande från reporoten.

```bash
for mode in 0 1 2; do
  bash scripts/fit-video.sh data/yellelk.mp4 "data/flow-run-$mode" 512 512 500 30 5.2 1.5 square 0 0 "$mode"
done
python3 scripts/video-refract.py data/flow-runs.html data/flow-run-{0,1,2}
```

## Tillfällig expansion

Med **Temporary nodes** över noll kan upp till så många kanter delas före transporten utan samtidig kollaps. Taket är 100 noder eller halva nodantalet om det är lägre. Förslag som inte klarar flödes- och bildtesterna fylls inte på med godtyckliga delningar. Värdet 0 behåller den tidigare parvisa metoden.

Direkt efter transporten utvärderas samtliga inre noder. För varje tillåten kollaps beräknas förändringen i kvadratiskt pixelfel plus 0,45 gånger den kvadrerade visuella förändringen med befintliga färger. Vi kopierar den av målnodens två kantfärger som ligger närmast det borttagna hörnets färg. Stjärnor med lägst kostnad väljs i åtskilda grupper tills ursprungligt nodantal återställts. Vi kontrollerar geometrin både med extra noder och efter decimering. Färgoptimering, diagonalbyten och vanliga bildstyrda nodbyten följer därefter.

`track.csv` anger antalet extra noder i `extra_nodes`, hur många som överlevde decimeringen i `kept_after_prune` och bildfelet före decimeringen i `expanded_rmse`. `advected_rmse` gäller efter decimeringen men före färgoptimeringen. I `births.csv` anger `kept_after_prune` överlevnad för varje tillfällig nod. Efterföljande bildstyrda byten kan fortfarande ta bort den.

För att upprepa hjorttestet används samma startläge och klipp. Den sista körningen är en kontroll med delad budget, där tidiga delningar räknas av från de sena bytena. Utan den miljövariabeln behålls hela budgeten för sena byten vid tillfällig expansion.

```bash
for extra in 0 5 20; do
  bash scripts/fit-video.sh data/yellelk.mp4 "data/temporary-$extra" 512 512 500 30 5.2 1.5 square 0 0 2 "$extra"
done
VIDEO_SHARED_BUDGET=1 bash scripts/fit-video.sh data/yellelk.mp4 data/temporary-shared 512 512 500 30 5.2 1.5 square 0 0 2 20
```

## Färgbevarande

**Color retention** på 0 % kör den ursprungliga dämpade färgregressionen. Ett positivt värde aktiverar en annan metod. Transport och första positionskorrigeringen sker före färgoptimeringen. Vi rangordnar sedan befintliga noder efter summan av deras individuella hörnfärgers möjliga minskningar av det kvadrerade pixelfelet. Detta är en uppskattning eftersom flera hörn delar pixlar. Med 80 % och 500 noder tillåts högst 100 befintliga noder ändra färg under resten av bildsteget. Urvalet räknas om för varje ny ruta. Alla hörnfärger hos en utvald nod optimeras var för sig mot den aktuella residualen inom RGB-kuben.

Vid 100 % får endast nyfödda noder nya färger genom färgregression. Vid kantdelning kan de fyra nya hörnen avvika fritt från de interpolerade mittpunktsfärgerna. Vi kräver fortfarande en nettovinst efter visuell förändringskostnad och kollaps. Diagonalbyten och kollapser återanvänder befintliga färger i det här läget. Consec kan dessutom överföra färger vid kontakt. En ändrad topologi kan därför ändra färgerna som hör till en nod även vid 100 %.

I `track.csv` räknar `moved_nodes` överlevande noder vars position ändrats mellan två färdiga rutor. `unchanged_moved` kräver exakt samma samling RGB-värden på utgående halvkanter, inklusive antal men oavsett ordning. `reused_moved` kräver att varje slutvärde fanns vid samma nod före rörelsen. Jämförelsen görs före exportens avrundning. I `births.csv` mäter `birth_rgb_rms` RMS-avvikelsen över de fyra nya hörnens tre kanaler från respektive sidas interpolerade mittpunkt vid delning, i enheter 0–255 före efterföljande optimeringspass.

## Konturstyrka i Refract

För varje inre kant integrerar vi det kvadrerade språnget mellan de två linjära RGB-profilerna längs kanten. RMS över kanalläge och kantposition ger J i enheter 0–255. För vart och ett av de tre färgfälten använder vi en grafyta där hela kanalintervallet motsvarar 10 samplingspixlar i höjd. A är medelvinkeln i grader mellan ytornas normaler över kanten. Detta är ett kontinuerligt RGB-mått med egen skala, skilt från Femtons binära `line()`.

Styrkan är `S = 1 − exp(−(J/55)² − (A/55)²)`.

`births.csv` innehåller samplingskoordinater från övre vänstra hörnet före och efter den första förflyttningen, J, A och S. Jämför två körningar med identiska källrutor med följande kommando. Behåll utdatafilen på samma relativa plats till körningarna. Den refererar direkt till deras bilder.

```bash
python3 scripts/video-compare.py data/temporary-0 data/temporary-20 data/compare-splits.html
```

## Kommandorad och referensinställningar

Efter in- och utdata tar skriptet bredd, höjd, nodantal, fps, startsekund, **längd** i sekunder (0 till slutet) och utsnitt (`square` eller `full`). Argument 10 är reserverat för kompatibilitet med äldre anrop. Skriv 0 där om du anger efterföljande argument. Dessa är färgbevarande i procent, refract-läge (0 av, 1 flöde, 2 flöde och bild, 3 divergens längs kant, 4 halverad tidig budget, 5 divergens vid mitten, 6 temporal trigondelning, 7 rörelsekonturer) och maximalt antal tillfälliga noder. Alla tre har förvalet 0. Vid `full` anger man båda måtten i rätt proportion. Appen beräknar dem från långsidan.

Argument 14 anger ljushetsvikt (0–95 procent), 15 tillåter flippar vid korrigering (0 av, 1 på) och 16 väljer extrasteg (0 inget, 1 gradient, 2 lokal kontrasttransport, 3 Sliced simultaneous, 4 Sliced sequential, 5 Sliced weighted). Alla tre har förvalet 0. Argument 17 är reserverat för äldre körningar. Ange 0. Argument 18 och 19 i läge 7 anger multiplikator för tidiga delningar och temporal koherens i procent. Förvalen är 1 och 0.

### Yellelk med standardargument

Kör från repo-roten och välj en ny målmapp. Räkna med cirka 2 GB ledigt för bildserier och arbetsfiler.

```bash
bash scripts/fit-video.sh data/yellelk.mp4 data/yellelk-ny
```

Öppna `index.html` i målmappen. Piltangenterna stegar genom klippet. Där finns även tre tysta videor. I `compare.mp4` visas indata, färgyta och trådnät från vänster till höger. Varje fil i `qua/` kan öppnas direkt i Femton med Edge-visning. Numreringen börjar vid 0000, tre sekunder in i originalet.

## Vad som optimeras

FFmpeg tar mittkvadraten av varje bild och skalar till 512 × 512 med Lanczos, vid 30 fps. Målet är att den affina färgytans medelvärde inom varje pixel ska matcha dessa RGB-värden. Alla trianglar som överlappar pixeln bidrar innan differensen kvadreras. Pixelmedelvärden beräknas i bildens kodade RGB, som i Mesh Studio.

Första rutan får en egen optimering. Ett rutnät med 64 × 64 celler har 4 225 noder. Vi decimerar till 500 noder, inklusive bildranden. Fyra interna hjälpnoder utanför bilden räknas aldrig in. Vi använder C under den dyra sökningen efter kollapser och de första 16 omfördelningsstegen eftersom dess oberoende triangelproblem kan köras parallellt. Sedan följer tre steg med B. Från och med denna startmesh arbetar hela spårningen med B.

## Ett steg genom videon

1. OpenCV DIS skattar optiskt flöde från föregående bild till nästa. Noderna följer flödet med dämpning nära randen och en liten utjämning vid kraftigt utdragna grannskap. Randnoderna ligger still. Förflyttningarna varvas i delsteg på högst 1,5 px. Vi kontrollerar geometrin före varje Consec-anrop. Vi godtar högst en förutsagd transversal korsning per delsteg och halverar tvetydiga förslag upp till åtta försök. En återstående förflyttning kan utebli. Vid korsning övertar den nya färgytan färgen vid kontakt enligt Consec.
2. Vi mäter den flyttade meshens fel före ny färgregression. Sedan tar vi ett dämpat steg i färgkoordinaterna. Alla färger hålls inom RGB-kuben.
3. En analytisk positionsgradient för B har en inre term från ändrad barycentrisk interpolation och en randterm från förflyttningen av färgsprång. Randintegralen delas vid pixelgränser. Med miljövariabeln `VERIFY_GRADIENT=1` kontrolleras den första övergången med centrala differenser. Vi prioriterar upp till 130 noder per pass, prövar rörelsen med bibehållna färger och accepterar bara en förbättring. Korrigeringarna begränsas till rörelser utan korsningar.
4. Under första passet prövar vi också bildstyrda diagonalbyten. Vi skattar färger för den alternativa trianguleringen och kräver en förbättring som täcker både en marginal och 0,24 gånger den kvadrerade ändringen i predikterade pixlar. Högst 18 byten godtas per bildruta. Detta är ett mjukt villkor för visuell kontinuitet. Det hindrar inte alla förändringar inom en pixel.
5. En billig kollaps kopplas till en delning av en inre kant i ett område med högt bildfel. Vi interpolerar färgen separat på vardera sidan och prövar rörelser på ±0,6 och ±2 px längs kantnormalen. De nya hörnfärgerna får justeras högst 0,09 per kanal i detta försök. Båda ingreppen bedöms tillsammans mot den aktuella residualen. Varje godtaget par behåller nodantalet. Budgeten växer med den sammanlagda rörelsen till maximalt 12 par per bildruta.
6. Vi stannar efter ett pass med mindre än 1,5 procent minskning av det totala kvadratiska felet, senast efter tre pass. Vid varje pass jämför vi den lokalt uppdaterade residualen med en fullständig omräkning.

Valideringen kontrollerar bland annat orientering, tvillingkanter, Euler-relation, nodantal och total area. Renderaren läser tillbaka varje exporterad .qua, kontrollerar geometrin igen och interpolerar hörnfärgerna vid 2 048 × 2 048 innan bilden reduceras till 1 024 × 1 024. Källbilden används bara som referens och syns i jämförelsens vänstra ruta.

## Mätdata

I `track.csv` är `prev_rmse`, `advected_rmse` och `final_rmse` felet mot **samma aktuella bild** hos föregående mesh, efter transport och efter hela uppdateringen. Felet mäts före exportens färgavrundning. `flow_px` summerar nodernas nettoförflyttning i transportsteget. `subdivisions` räknar förkastade delsteg, `crossings` är Consec-anrop med en förutsagd korsning och bekräftad flip, `corrections` är accepterade gradientsteg. `diagonals` och `transfers` räknar byten respektive kollaps/delning-par. `diagonal_change` och `transfer_change` summerar kvadratiska ändringar per operation och omvandlar dem till RMSE-skala. De är inte ett mått på flimmer mellan två färdiga rutor. `seconds` omfattar spårning och export, exklusive förberedelser, beräkning av optiskt flöde och rendering.

### Tidigare studie av koherens och rörelseminne

Rörelseminnet togs bort efter försöket. Äldre resultat kan fortfarande visas. Nya körningar ignorerar värdet i den reserverade positionen.

Jämförelsen i `data/history.html` använder 1 500 noder på Yellelk och 320 på bruscirkeln. Tabellen gäller exporterade meshbilder i 201 övergångar från 3 s på Yellelk. Båda RMSE-kolumnerna är medelvärden per bildruta efter återinläsning och 4× supersampling. Förändringsfelet använder i snitt 96,6 % av pixlarna. Den sista kolumnen gäller andelen cirkelvinklar som täcks i båda rutorna i ett par, med 2 px och 20° tolerans.

| Minne | Delningar | Koherens | RGB | Förändring | Bestående täckning |
|---:|---:|---:|---:|---:|---:|
| 0 | 1× | 0 | 18,96 | 6,59 | 57,4 % |
| 65 | 1× | 0 | 18,93 | 6,46 | 42,7 % |
| 0 | 3× | 0 | 17,77 | 6,23 | 59,2 % |
| 0 | 1× | 35 | 19,89 | 6,16 | 63,0 % |
| 65 | 3× | 0 | 17,85 | 6,23 | 45,7 % |
| 0 | 3× | 35 | 18,53 | 5,88 | 67,0 % |
| 65 | 3× | 35 | 18,43 | 5,86 | 52,2 % |

En separat färgkontroll på baklyktan använder källpixlar med R−G över 65 i x = [176,245), y = [235,265), rutorna 146–170. Medelvärdet av R−G på dessa platser var 128,6 i källan, 43,6 i baslinjen och 63,5 med 3× och 35 % koherens utan minne. En förbättring i färg säger inte om konturen sitter rätt. Vid 8,1 s syns fortfarande utsmetning längs lyktraden.

### Fem attribut i Video Studio

Jämförelsen i `data/attributes.html` byggs med `python3 scripts/video-history.py --attributes` efter `video-coherence.py` på körningarna nedan. Yellelk har 1 500 noder och bruscirkeln 320. Varje serie använder samma startmesh och DIS-flöde, 1× tidig budget, ingen expansion, ingen extra koherens och tillåtna kinetiska korrigeringsflippar. Bildfelen avser renderade exporter efter startrutan, medel över 201 övergångar på Yellelk. Randtäckning avser geometrin inom 2 px och 20° på bruscirkeln över 30 övergångar, oavsett styrka hos hastighetssprånget.

| Suffix | Modell | Gräns | Vikt | RGB | Förändring | Randtäckning |
|---|---|---:|---:|---:|---:|---:|
| Ursprunglig | Konstant | 0 | 0,15 | 18,96 | 6,59 | 69,8 % |
| -flat05 | Konstant | 0,05 | 0,15 | 19,11 | 6,56 | 69,4 % |
| -affine0 | Affin | 0 | 0,15 | 17,49 | 6,29 | 41,2 % |
| -unified | Affin | 0,05 | 0,15 | 17,49 | 6,28 | 39,8 % |
| -heavy | Affin | 0,05 | 0,60 | 17,64 | 6,40 | 41,1 % |
| -veto | Affin med veto | 0,05 | 0,15 | 17,30 | 6,21 | 42,8 % |
| -mask | Affin med filter | 0,05 | 0,15 | 17,55 | 6,29 | 41,6 % |

Affin hastighet kan beskriva en mjuk övergång inne i en trigon. DIS och den efterföljande gaussiska filtreringen ger redan en sådan övergång vid bruscirkeln. Bytet av modell påverkar även nodtransporten. För att isolera effekterna behöver de två faktorerna varieras separat.

### Punktobservationer av hastighet

Under **Temporal · motion contours** väljer **Velocity observations → Pixel centers** punktmodellen (argument 26 till `fit-video.sh` är 1, förval 0 för pixelkvadrater). **Affine RGB + velocity** styr om rörelsen får variera linjärt inom trigonen. RGB behåller pixelmedelvärdesmodellen.

Pixelcentrum på delade kanter tillhör precis en trigon enligt Mesh Studios halvöppna regel. Minstakvadratplanet beräknas i bildkoordinater. Kollineära punkter ger lutning endast längs linjen. En ensam punkt ger konstant hastighet. En tom trigon ger noll kostnad och noll skattad hastighet i diagnostiken. Ingen lutning extrapoleras till nodtransporten, som i punktläget använder samplat flöde. Den optimala punktkostnaden är konstant mellan ändringar av punkttillhörighet. RGB föreslår gradientsteg och rörelsekostnaden deltar i bedömningen av de faktiska stegen, diagonalbytena, sena delningarna och kollapserna.

#### Bruscirkeln och Yellelk

Öppna `data/points/index.html`. **Fast geometri** utgår från en referenskörning med samplad transport och noll vikt på rörelsefel. Varje ruta börjar om från just den rutans referensmesh. Vi jämför samma 15 368 giltiga par över 30 rutor. Vi rangordnar efter rörelsevinst minus area gånger 0,05² och tar positiva byten i fallande ordning med högst ett byte per trigon. I pixelmedelvärdesmodellen löser vi först hela meshens minsta kvadratproblem, sedan båda diagonalerna lokalt med övriga trigoners bidrag till varje pixel låsta. Par väljs utifrån samma utgångsläge. Närliggande byten kan påverka samma pixel. Detta är ett fristående test av en omgång diagonalval med ren KDDT.

**Löpande mesh** har samma samplade transportregel i alla varianter genom miljövariabeln `VIDEO_SAMPLE_TRANSPORT=1`. I studion använder den affina pixelkvadratsmodellen normalt vinkelviktade hörnhastigheter. Tillstånd och därmed nodbanor kan skilja sig redan efter första optimeringspasset. Inställningarna är blandad röst, vikt 0,15, gräns 0,05, utan veto och utan förändringsfilter. Tre flöden jämförs på bruscirkeln. Exakt anger 3 px/ruta inom den aktuella skivan respektive 0 utanför. DIS används med och utan efterföljande gaussisk utjämning. Samtliga tre gäller både framåt- och bakåtfält.

I den här serien mäts cirkelranden från (78,5 + 3t, 96,5). Äldre tabeller ovan använde pixelindex (78 + 3t, 96) utan halvpx-förskjutning till centrum. Det påverkar enbart utvärderingen. För reproduktion med arkiverade startmeshar och bildserier i `data/{noise-7,motion-mesh}-unified` behövs SciPy samt byggda objekt från `scripts/build-fit.sh`. Kör `bash scripts/video-point-study.sh` i en arbetskopia där `data/points` är ledig. För att enbart bygga om jämförelsesidan från resultaten, kör `python3 scripts/video-points.py`.

### Renodlade modeller A och E

`data/pure/index.html` visar två samtidiga rader med valbart flöde. I vänsterspalten visas källan och hastigheten i den nedre radens målfält. Bakåtflödet visas teckenvänt. Varje katalog med suffix -A eller -E har samtliga exporter i `qua/`. Experimentet körs med `VIDEO_PURE=1` i den fristående spåraren. Video Studios ordinarie val av observation ändrar enbart rörelsekomponenterna.

* A passar areaviktade medel för alla fem attribut över varje trigon. Färgfelet summeras separat för varje pixelöverlapp. Kostnaden för visuell förändring beräknas på renderade pixelmedelvärden.
* E passar fem affina funktioner mot pixelcentrum. RGB optimeras med Mesh Studios iterativa hörnlösare inom färgomfånget och rörelsen med fri regression. Trigoner utan observationer behåller sina ingångsfärger. Kostnaden för visuell förändring beräknas på punktprover.
* Samma startgeometri används och färgerna anpassas om från ruta noll. Båda använder Consec, tidiga trigondelningar, omfördelning, bild och rörelse med röstvikt 0,15 samt brusgräns 0,05. För korrigering används ändliga steg i upp till fyra riktningar för högst 130 noder per pass med ompassning av berörda trigoner. Det undviker att använda en kontinuerlig bildgradient vid punktprover. Jämför exporter med `coherence.csv`, eftersom de interna felen i `track.csv` har olika observationsmodeller.
* DIS + Gauss har det vanliga 9 × 9-filtret med σ = 2. DIS hoppar över filtret. Den punktvisa varianten börjar med detta senare DIS-fält för varje riktning. Varje pixel jämför det ursprungliga subpixelförslaget med de 25 pixelcentrumen närmast den avrundade positionen i en 5 × 5-kvadrat. Vi minimerar summan av kvadrerade RGB-skillnader på skalan 0–255 plus 192 gånger kvadrerat avstånd från förslaget i pixlar. Vikten motsvarar ett RMS-fel på åtta färgsteg för en pixels avvikelse. Utanför bildytan behålls förslaget. Punktkorrigeringen är oberoende mellan pixlar men DIS använder fortfarande grannskap.
* För Yellelk använder alla körningar samma samplade bild och samma utvärderingsbanor från DIS + Gauss via `evaluation.bin`. För bruscirkeln används den analytiska rörelsen och kända ocklusioner. Den syntetiska texturen flyttas exakt tre heltalspixlar, vilket gynnar sökningen bland pixelcentrum.

För att reproducera behövs resultatkatalogerna från punktstudien ovan, de kompilerade objekten och `video-render`. Kör `bash scripts/video-pure-study.sh` med ledig katalog `data/pure`. Bygg om enbart visningen med `python3 scripts/video-pure.py`.
