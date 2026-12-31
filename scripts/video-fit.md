# Video Studio

Kör `npm run dev` och öppna `/video.html` på localhost. Den lokala utvecklingsservern kör optimeraren. En statisk kopia av sidan saknar den funktionaliteten. Förutom projektets vanliga Node-miljö behövs Linux eller WSL med bash, g++, OpenMP, FFmpeg inklusive ffprobe och libx264 samt Python 3 med NumPy och OpenCV (DIS).

Välj en egen video med **Browse** eller använd `data/yellelk.mp4` med **Example**. Videon kopieras lokalt till `.wasm-build/video-sources/` vid uppladdning. Den används för förhandsvisning och flera körningar. Kopior kan finnas kvar efter serverstopp. Ange start- och sluttid i sekunder eller använd tidslinjen och **Set start** respektive **Set end**. **Full frame** behåller hela bilden och avrundar kortsidan till jämnt pixelantal. **Center square** tar mittkvadraten. Både liggande och stående format stöds. Samplingen förutsätter kvadratiska källpixlar.

**Fit video** skriver till en ny katalog i `data/video-studio/`. Diskbehovet kan bli stort eftersom vi sparar PNG-serier och en mesh för varje ruta. Avbrutna jobb kan lämna delresultat. **Sample**, **Mesh** och **Edges** visar samma ruta i olika representationer. **Show splits** ritar en ring vid varje delning och ett streck till den första nya positionen. Efterföljande gradientsteg kan flytta noden ytterligare. Markeringar är enbart en del av inspektionsvyn. **Gallery** öppnar körningens fristående `index.html`.

## Fritt nodantal i studion

**Free** är förval. **Initial nodes** gäller bara den första rutan. Därefter kan antalet både växa och krympa. Studion använder DIS, punktmodellen E, fri Consec och **Test against data** (Prov mot data) utan normalvillkor. **Fixed** återgår till den äldre spåraren med nodbyten och separata experimentinställningar.

**Growth per frame** styr hur många noder som får tillkomma före hygien och decimering.

- **Automatic** ger 4–24 platser beroende på nodernas sammanlagda förflyttning. Tudelning får högst hälften, Refract högst en fjärdedel. Trigondelning kan använda alla återstående platser.
- **Set limits** ger tre oberoende gränser. Noll stänger av respektive operation.
- **Unlimited** tar bort kvoterna. De geometriska villkoren kvarstår, liksom spärrar mot överlappande ingrepp. Testa ett kort klipp först. Diskuppskattningen utgår från startantalet.

Refract delar konturkanter längre än **Edge length** före transport. **Color + motion** godtar antingen färgkontur eller ett RMS-språng i hastighet över **Motion jump**. Ett tomt **Color jump** följer meshens vanliga konturmarkering. Ett tal jämförs direkt med det större färgavståndet i kantens båda ändar. Decimeringens egna färg- och rörelsetrösklar är oberoende av Refract. **Node splitting** skiljer rörelsesektorer som dras isär. **Sensitive** använder grundvillkoret och **Normal** kräver dessutom minst 2,6 i poäng efter dämpning nära randen.

Efter transport kan **Triangle splits** införa noder i trigoner som överskrider någon vald felgräns. Decimeringen provar i sin tur hur mycket det *totala kvadratfelet ökar* efter en sammanslagning. Båda toleranserna anges som motsvarande fel för en enda pixel. **Decimation → Off** stänger av decimeringen. Hygien av korta kanter (0,35 px) körs separat även då.

I resultatet visar **Show splits** Refract i cyan, tudelning i rosa och trigondelning i gult. **Node counts** ger antalet noder per ruta. **Decimation CSV** skiljer korta sammanslagningar från decimering. För fri spårning innehåller andra raden i `params.txt` argument 28–47 till `fit-video.sh` i ordningen `free policy maxTears maxEdges maxFaces contours length jump interior rgb speed rule lossRGB lossMotion splitScore colorJump mergeJump mergeMean mergeSpeed mergeAngle`.

## Ljushet och rörelse (Fixed)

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

### Direkt rörelse ur två RGB-bilder

Öppna `data/direct/index.html`. Kör `bash scripts/video-direct-study.sh` med ledig katalog `data/direct`, tidigare E-resultat i `data/pure`, kompilerade objekt och `video-render`. `python3 scripts/video-direct.py` bygger om bara jämförelsen. `python3 scripts/video-direct-test.py` kontrollerar det kopplade ekvationssystemet mot NumPys explicita minstakvadratlösning i första övergången på båda klippen med nollstart.

Samtliga direktförsök använder ren E. Spåraren läser enbart samplade bildrutor ur `frames.bin`. På källmeshen skattas framåtrörelsen. En nod tar ett vinkelviktat medel av incidenta hörnhastigheter. En rasterisering av anpassningen ger underlag för tidiga trigondelningar. Efter transport med Consec skattas det omvända sambandet på målmeshen, med hastighetens tecken vänt. Samma ekvationer används sedan för alla kandidater i den rutan. Varje positionssteg, diagonal och kollaps bedöms med ompassade hastigheter. Referensbanor läses enbart av den separata utvärderingen från `evaluation.bin`. För Yellelk bygger dessa på DIS med utjämning. Bruscirkeln använder sin kända rörelse.

För varje punkt p i trigonen linjäriserar vi färgmatchningen runt en heltalsförskjutning d. För varje RGB-komponent ger den andra bildens centraldifferens g vid p+d en ekvation

    g · Σᵢ λᵢ(p) vᵢ ≈ ±(I₁(p) − I₂(p+d) + g · d)

λ är barycentriska koordinater. Tecknet är positivt för framåtpasset och negativt för det omvända. Komponenterna delar vikten 1/(0,003 + Σ ‖g‖²). De sex obekanta hörnkomponenterna löses med Cholesky och en svag kvadratisk kostnad mot stillhet, 0,001 (1 + n/3) gånger summan av kvadrerade hörnhastigheter vid n prover. En helt homogen yta ger alltså ingen egen transport. I regioner med gradient i bara en riktning dämpas den obestämda tangentrörelsen. Det är ett experimentellt val. Rörelsefelet i KDDT är nu ett viktat linjäriserat färgfel inklusive regulariseringen. Vikten 0,15 och brusgränsen 0,05 har behållits numeriskt, men deras fysiska tolkning skiljer sig från direkt observerade hastigheter.

* `VIDEO_DIRECT=zero` använder d = 0.
* `search` prövar heltal från −5 till 5 per axel för varje trigon på upp till 32 punkter med begränsat RGB-fel och svag kostnad för avståndet.
* `neighbors` tillåter varje punkt att pröva även noll och de tre angränsande trigonernas förslag. Byte kräver mer än 0,003 i minskad summa av kvadrerade RGB-fel på skalan 0–1.

I vyn mäts punktfelet mot målbilden före rörelse, efter tidiga ingrepp och kinetisk transport, samt efter färg- och geometrioptimering. Det mellersta värdet inkluderar tidiga delningar och kollapser. Det fungerar som en indikator på visuell retention. Det slutliga RGB-felet och förändringsfelet mäts separat på de renderade exporterna. Videons 202 rutor och cirkelns 31 rutor sparas som .qua. I visningen visas rutor 120–180 för Yellelk och 1–30 för cirkeln.

### Fri rörelse efter sista observationen

Öppna `data/free/index.html` från disk eller via Vite. Kör `bash scripts/video-free-study.sh` med ledig katalog `data/free`, tidigare E-körning i `data/pure/elk-E` och byggda objekt i `.wasm-build/fit`. `python3 scripts/video-free-view.py` bygger om bara visningen.

Starten är ruta 153 vid 8,100 s i Yellelk med DIS + Gauss. Spåraren får bara denna .qua, dess matchande rader i velocity.csv och geometriinställningarna. Startfältet är inkommande skattad rörelse, med vy vänd från bildens till meshens koordinatsystem. Alla 2 921 trigoner matchas via sina tre positioner i cyklisk ordning. Under följande 60 steg används ingen ny bild, bildregression, färgblandning eller flödesobservation.

* **full** är grundförsöket. Hastigheterna tillhör trigonhörnen. En inre nod får det vinkelviktade medlet i början av varje steg. Consec är fri att utföra kedjor av flippar och för över hastigheten med samma interpolation som färgen. Gränsnoderna ligger stilla. Vid kollision med en annan nod eller yttergränsen förkortas rörelsen. Hela nätet flyttas i omväxlande delsteg på högst 0,75 px.
* **inertia** håller fast vid nodens initiala medelvärde genom alla topologibyten. Hörnattributen finns kvar för jämförelsen men styr bara det första steget.
* **base** är en kontroll med högst en tvärgående flip per delsteg. Förslag som kräver mer förkortas.
* **refract** lägger efter varje steg till högst 80 noder på långa inre färg- eller rörelsekanter. Gränsen är 2 px respektive 0,75 px/steg i RMS-språng. Prioritet ges åt längden gånger 0,35 plus språnget begränsat till 4. Inga två delningar tar samma trigon i anspråk under ett pass. Detta är en begränsad budget, inte en garanti om 2 px maximal kantlängd.
* **hygiene** lägger före delningarna till kollapser av mycket korta kanter (högst 0,35 px) och av korta stödkanter (högst 3 px) där Femtons can_merge_star tillåter det. Kollapsen kräver en giltig stjärna även efter den direkta sammanslagningen.
* **kddt** prövar efter hygienen även fria diagonalbyten. Samma normalbaserade kostnad som i Femtons statiska DDT appliceras på vx och vy. Byten skyddar färg- och rörelsekonturer och begränsar ändring av den befintliga ytan vid hörn och diagonalernas skärning till 6/255 per RGB-kanal och 0,25 px/steg för hastigheten. Förbättringen i lokal kostnad måste överstiga 0,0001. Detta är en geometrisk KDDT utan externa observationer.
* **sector** använder samma ingrepp men noden väljer den faktiska hörnhastighet som ligger närmast vinkelmedlet.

Varje försök har PNG-filer i `frames/`, mesh i `qua/` och separata hörnhastigheter i `field/`. Varje .bin innehåller per trigon tre uppsättningar x,y,vx,vy som float32 i bildkoordinater. Varje .nodes innehåller id,x,y per nod. Vid kollaps följer spårningen den kvarvarande nodens id. Statistikens crossings räknar delsteg med minst en flip, limited noder som missade avsett slutläge med mer än 0,05 px. Rörelserna vid bildkanten påverkar särskilt senare steg. I samtliga fall kontrolleras att trianglarna har positiv area, att tvillingkanterna och Eulers samband stämmer och att totala arean är oförändrad. Renderaren öppnar alla exporter på nytt.

### Senare frisläppning

Kör `bash scripts/video-free-study.sh 158` respektive `bash scripts/video-free-study.sh 167` med samma underlag. Utan argument används 153. Varje körning kräver en ny utdatakatalog. När alla tre finns kan jämförelsen byggas med `mkdir -p data/free-compare && cp scripts/video-release.html data/free-compare/index.html`.

Jämförelsen synkroniserar Consec efter antal fria steg. Startområdet i bildkoordinater är 285 ≤ x < 410 och 190 ≤ y < 320. Varje körning följer sina egna startnoder. Vid steg 30 ligger 20 av 94, 0 av 99 respektive 0 av 121 till vänster om x = 210. Detta mäter den observerade vänsterdriften i ett valt utsnitt. En senare frisläppning ändrar både startgeometrin och hastighetsfältet.

### Rörelsekontur och fler pass vid 8,267 s

Efter grundstudien för ruta 158 körs `bash scripts/video-free-motion.sh` en gång. Öppna `data/free-158/index.html?motion` för jämförelsen. Alla tre tillägg utgår från kddt och behåller vinkelmedel och gränserna för representationsändring vid frivillig flip.

* contour sänker gränsen för skydd i KDDT och urval i Refract från 0,75 till 0,20 px/steg. I delningspoängen sänks bastermen från 0,35 till 0,0875. Hygienen använder samma sänkta tröskel utom vid den kortaste längdklassen.
* passes kör upp till fem KDDT-pass per steg och avbryter vid ett pass utan byten.
* both kombinerar dessa två ändringar.

Antal frivilliga flippar under 60 steg var 4 702 för kddt, 6 374 för contour, 6 409 för passes och 8 371 för both. Alla delade 4 800 kanter. Antalen beskriver aktivitet och säger inget om kvalitet eller hur många olika kanter som berörts.

### Skydda rörelsekontur vid decimering

Kör `bash scripts/video-free-motion.sh guard` efter grundstudien vid ruta 158. Jämför i `data/free-158/index.html?guard`. Ursprunglig KDDT undantar längder ≤ 0,35 px från konturkontrollen vid sammanslagning. Både guard och ends granskar alla längder samt de två kanter vid målnoden som får nya grannar. Guard använder RMS över 0,75 px/steg. Ends skyddar om någon ändpunkt överstiger samma gräns. Det tidigare RMS-villkoret för längre kanter behålls och är där redundant för ends. Detta är lokala skydd i den fria simuleringens hygien. Kinetiska flippar och övriga processer kan fortsatt förändra konturer.

### Noddelning längs rörelsesektorer

`Complex::split_node` delar en inre nod i ett plant nät. Två utgående halvkanter avgränsar det sammanhängande intervallet som flyttas till den nya noden. Operationen kontrollerar orienteringarna innan nätet ändras. De två nya trigonerna ärver var för sig hörnfärger och hörnhastigheter från den trigon som separationslinjen skär. Vid exakt träff på en befintlig kant avgör stjärnans iterationsordning vilken sida som används. Torus stöds inte.

I `scripts/video-split.h` bildar hastighetssprång över 0,75 px/steg vid noden sektorgränser. Vi testar par av rörelsesektorer med olika vinkelmedelhastigheter. Båda ska peka utåt i förhållande till skillnadsvektorn, mätt med sektorernas genomsnittliga radiella riktningar. Halva den projicerade relativa öppningen ska vara minst 0,4 px/steg. Vi rangordnar efter kvadrerad öppning gånger w₁w₂/(w₁+w₂) där w är sektorvinkeln. Den ideala separationslinjen är vinkelrät mot hastighetsskillnaden. Varje halvlinje väljer närmaste kant i den genomskurna trigonen. Q placeras 0,42 px från P, med halvering vid behov. Nästa transport går genom Consec. Det avsiktliga undantaget för hygien vid 0,35 px finns kvar.

Sektorarv ändrar bara färgen i de två nya trigonernas P- och Q-hörn. Ett snitts styrka är 4αβ/(α+β)² där α och β är vinklarna till färgsektorns gränser. Varje sida tar emot andelen w_motstående (1−w_egen) av den andras ursprungliga färg. Saknas en gräns sätts styrkan till noll. Vid två nollor behålls direkt arv.

Kör från repots rot för syntetiska tester och fri jämförelse efter grundstudien för ruta 158.

```bash
bash scripts/build-fit.sh
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-split-test.cpp .wasm-build/fit/*.o -o .wasm-build/fit/video-split-test
.wasm-build/fit/video-split-test
bash scripts/video-free-motion.sh tear
```

I `data/free-158/index.html?tear` visar ringarna platser före rörelse. Direkt arv (tear) och sektorarv (bleed) använder högst 12 av 80 delningar per steg före rörelse. Resten tillfaller Refract efter hygien och KDDT. I respektive `tears.csv` är initial och after avstånden direkt efter delning respektive efter Consec före hygien. För direkt arv ökade avståndet för 586 av 713 par, för sektorarv 586 av 716. Båda id:na återfanns efter hygien samma steg för 449 respektive 447 par. Att ett id försvinner behöver inte betyda att paret slogs samman med varandra.

I Video Studio väljs Node splitting under Motion contours med Affine RGB + velocity. Argument 27 till `fit-video.sh` är 0 (av), 1 (direkt) eller 2 (sektorarv). Upp till halva den tidiga budgeten avrundad uppåt går till noddelning. Övriga platser går till trigondelning. Även vid punktobservationer följer båda nya nodhalvorna vinkelmedlet under första transporten. Färgerna passas sedan om enligt vanliga regler. Kolumnen method i births.csv anger tear.

### Noddelning med observerat flöde

Kör `bash scripts/video-tear-study.sh` med arkivet `data/pure/elk-E` och en ny utdatakatalog `data/tear-video`. Öppna dess index.html. Alla varianter använder samma bildpar, DIS med gaussisk utjämning, modell E för både RGB och hastighet, 1 500 noder och en matchande kollaps per tidig födsel. Punktmodellen använder samplat flöde för vanliga noder och vinkelmedlet för båda halvorna vid delning. När rörelse och geometri skiljer sig kan den tillgängliga budgeten ändras mellan körningar.

* Hela sekvensen från 3 s har 202 rutor. Vid sen start återanvänds geometrin från ruta 158 i den tidigare E-körningen. Färg passas om, sedan följer 43 observerade bildpar. Dense fyrdubblar den tidiga budgeten i detta korta försök.
* VIDEO_TEAR_BORDER prioriterar efter förväntad rörelse med bildramens dämpning. VIDEO_TEAR_WINDOW ger enbart i en lokal kontroll förtur åt kandidater inom x ∈ [150,240), y ∈ [220,330) i bilden. Ingen av dessa ändrar standardregeln i studion.
* VIDEO_SPLIT_AUDIT loggar avstånd före och efter transport samt efter optimering i pairs.csv. Vid kollaps avslutas den borttagna nodens spår och målets spår följer med eventuell omallokering. Par räknas så länge båda noderna finns kvar även om deras gemensamma kant har flippats. Ålder 15 avser 15 bildpar efter bildrutan där delningen utfördes. Index i den sena körningen adderas till 158.

Kontrollera särskilt par 5 i late/window vid ruta 163–178. Ett litet initialt gap kan växa efter många steg. Lokalt vald förtur visar vad som kan ske inom det valda området och kan inte användas som belägg för automatisk lokalisering.

### Fri rörelse med färgstöd vid delningsbeslut

Efter grundstudien vid ruta 158 och tear, kör `bash scripts/video-free-motion.sh joint` och `bash scripts/video-free-motion.sh side`. Öppna `data/free-158/index.html?joint`. Samtliga behåller direkt färgarv, samma gräns för korta kollapser och högst 12 noddelningar av 80 delningar per steg. Inga regioner har förtur.

* joint låter riktad färgkontur också avgränsa sektorerna. För varje par av sektorer beräknas färgavståndet D mellan deras vinkelviktade medelfärger i RGB, transformerade till aktiv metrisk färgrymd. Faktorn 1 + D/(D + Contour E) skalar hastighetsskillnadens storlek vid tröskling och rangordning. Inga faktiska hastigheter skalas.
* interior använder samma regel med hastigheten i trigonens tyngdpunkt vid beslutet. Det är också areamedelvärdet för ett affint fält. meanonly gör detta utan färgstöd.
* side har samma beslutsregel som interior. Efter en delning ärver bara de fyra nya hörnen vid klyftan vinkelvägda trigonmedel från respektive sida. Befintliga hörn ändras inte vid själva delningen.

I de tre fallen med trigonmedel delas nod 92 vid steg 1. Vid steg 30 är avståndet mellan noderna 3,45 px för interior och 25,42 px för side, men båda noderna rör sig åt höger i båda fallen. Avstånd mellan noder är inte ett mått på frilagd bakgrund.

### Syntetisk reva med jämviktsarv

Kör `bash scripts/video-crack-study.sh` med ny utdatakatalog `data/crack`. Öppna index.html lokalt eller med `?time` för jämförelsen av delsteg. Varje katalog innehåller PNG, qua, hörnfält, noder, stats.csv och events.csv. Visaren kräver inga nya simuleringar. Den mörka överlagringen visar trigoner med alla tre hastigheterna lika med den gemensamma driften. Slå av den för att granska den faktiska färgytan.

Grunden är 16 × 16 triangulerade kvadrater i 256 × 256 px. På vänster sida är hastigheten −1 och på höger +1 horisontellt, med en avtagande faktor i de yttersta 64 px mot respektive lodrät ram. Ytterramen är fixerad. Driftprovet adderar +0,25 före dämpningen. En enda påtvingad delning i mitten öppnar 0,42 px. Samtliga följande beslut sker i hela nätet. Ingen historik eller avstånd till spetsen används vid beslutet. Varje pass behandlar kandidater i fallande poängordning och hoppar över grannar till redan delade noder. Alla tester använder Consec och vinkelmedel. Bara vid jämviktsarv får de sex nya trigonhörnen medelvärdet av de två separerande sektorernas medelhastigheter. Direkt färgarv i alla försök.

Med ordinarie urval och utan extra poänggräns sker spontana delningar även utan startreva. Vi sökte därför en tröskel för att isolera fortplantning. På den raka linjen har båda halvcirklarna vikt π, radiella medelvärden ±2/π och relativ hastighet 2. Poängen är (4/π)² π/2 = 8/π ≈ 2,546. Den kan öka när jämviktssektorn öppnar sig och ändrar omgivningens vinklar. Vid 2,55, 2,60 respektive 2,64 når jämviktsfältet båda kanterna efter 8, 15 respektive 36 steg utan underhåll. Vid 2,70 stannar det vid startdelningen. Dessa värden gäller detta hastighetsfält och är inte universella. I driftprovet stämmer de första centrala händelserna med grundprovet efter koordinatförskjutning. Den fasta ramen bryter translationssymmetrin.

Med hygien, KDDT och Refract vid varje helt steg och fyra vinkeluppdateringar per steg gav en delningsprövning 6 följddelningar och fyra prövningar 130 vid 2,60. I första fallet föll övre spetsens poäng från cirka 2,673 efter steg 4 till 2,547 efter steg 5. I andra fallet nådde jämviktsfältet hela höjden vid steg 19. Spalten touches mäter om noden redan före delning gränsade till en hel jämviktstrigon, gapAngle anger dessas totala hörnvinkel i radianer. Ingen av dessa loggvariabler styr beslutet. Utan start respektive med direkt hastighetsarv blev det inga följddelningar i kontrollen med fyra prövningar. En rörelsekontur som fortplantas garanterar inte en sammanhängande ny färgregion.

### Färgarv i I och T

Kör `bash scripts/video-crack-color.sh` efter grundförsöket. Visaren i `data/crack/index.html` tar frågesträngarna `?i`, `?t`, `?ifine` och `?tfine`. En startdelning i mitten, jämviktshastighet och samma tröskel 2,60 används genomgående. För T är övre halvan ett stillastående gult område. Rörelsen under taket är densamma som i I. Med Refract används även hygien, KDDT och fyra delningsprövningar per steg. Färg påverkar dessa ingrepp, så de förfinade varianterna kan få olika trianguleringar.

* MeanI identifierar två utgående färgkonturer när sprickans två valda kanter är just dessa. Läs båda sidor före delning. Sätt mittfärgen till RGB-medlet av sidornas färger över de två snitten, och varje bortre hörn till medlet av dess två sidor. Vid senare T-korsningar används bisektorregeln.
* Continue tillåter även överföring till det bortre hörnet när snittkanten är en färgkontur.
* Flow använder ett vinkelvägt färgmedel av hörn nära jämviktshastigheten. Vikten avtar linjärt till noll vid 0,375 px/steg, halva rörelsetröskeln. Vid bortre hörn behålls en intilliggande färg från en matchande sida om sådan finns. Annars fortsätter spetsens färg. Saknas matchande hörn vid noden används Continue inklusive I-regeln. Dessa färgval är lokala experiment i den syntetiska studien.

`roof.csv` jämför det renderade gula området med jämviktsfältet under T-taket i en bild på 512 × 512. Testet kräver högst två nivåers skillnad per RGB-kanal och utesluter en pixels rand runt fältet. Vid steg 48 matchade 17 747 av 17 747 inre prover i tflow och 17 481 av 18 127 i tflowfine. Inget gult prov hittades utanför det utvidgade fältet i nedre halvan vid de tre mättillfällena.

### T med olika starttäthet

Efter färgförsöken kör `bash scripts/video-crack-scale.sh`. Jämför `?scale` och `?spikes`. Syntetiska 256 × 256 koordinater, startceller 16, 4 och 2 px, gräns för Refract 2 px. PNG visas i 512 × 512. I grid2ref är hygien och KDDT avstängda. Vid steg 6 har den högra rörelsekonturen vid y = 134, 135, 136 respektive x = 131,99, 129,69, 132,11 px och vinkelmedelhastigheter 0,83, 0,13, 0,88 px/steg. Första kinetiska flippen i detta försök sker vid steg 8. Detta isolerar en förstärkning före flippar. Ingen jämförelse med Concur har gjorts.

### I med stillastående höger sida

Kör `bash scripts/video-crack-layers.sh` från repots rot med ledig
`data/crack-layers`. Öppna sedan `data/crack-layers/index.html`.
Visaren kan byggas om separat med `python3 scripts/video-crack-layers.py`.

Ett nät med 16 × 16 celler över 256 × 256 px får initialt −8, −4 eller −2
till vänster om mittlinjen och 0 till höger. Farten avtar linjärt över de
yttersta 64 px mot vänster rand. Ingen ny sampling sker. Varje sparat steg
omfattar fyra delsteg på 1/32 tidsenhet. Mittnoden delas först utom i
noseed. Därefter föreslår enbart rörelsesektorerna tudelningar. Gränsen
för poäng är 2,60 utom i sensitive och flatlow som använder 0.
Refract använder längdgräns 8 px för både färg och rörelse.
Bare kör utan hygien, KDDT och Refract.

`events.csv` räknar lyckade tudelningar inklusive eventuell startdelning.
low_vx och high_vx är sektorernas hastigheter före delningen, vx deras
medelvärde och color_lines antalet line()-kanter vid noden före delningen.
I `stats.csv` ingår även Refract i splits. Antalet händelser säger inget
ensamt om hur många klyftor som överlever. Visaren interpolerar vx inom
varje trigon från dess tre hörn. Färgytan kommer från den vanliga renderaren.

### Hela sekvenser med kinetisk tudelning

Kör från repots rot med lediga utdatakataloger `data/video-layers` och
`data/video-sequences`. Behåll den första katalogen eftersom den andra
länkar till de gemensamma ingångsdata som beräknas där.

```bash
bash scripts/video-layers-input.sh
bash scripts/video-layers-run.sh
python3 scripts/video-layers-render.py
python3 scripts/video-layers-view.py
```

Öppna `data/video-sequences/index.html`. Varje klipp har en jämförelsefilm
och separata `mesh.mp4`, `mesh/`, `wire/` och `qua/` för varje variant.
Bilderna renderas från återöppnade .qua-filer. PNG-visaren stegar synkront
och kan gå långsammare än valt tempo vid hög avkodningslast.
Videofilerna är stumma och går i 30 fps.

Yellelk använder en mittkvadrat i 512 × 512. Yellbighorn använder hela
480 × 270. Samtliga får 1 500 noder, samma startmesh inom klippet och
samma framåt- och bakåtflöde från DIS. Efter start används punktmodell E,
Consec och viktad diagonaloptimering. Hastigheter skattas om vid varje
bildpar. Under transporten använder båda halvorna av en delad nod och
nya Refract-noder vinkelmedel. Övriga noder använder det samplade flödet.

Försöksläget aktiveras av `VIDEO_LAYER_SCORE` med `VIDEO_PURE=1`,
rörelsekontur, fast nodantal och fyrdubblad tidig budget. Kontrollens
noddelning är avstängd. De övriga använder 2,60 respektive 0 som lägsta
poäng för rörelsesektorerna efter dämpning nära randen
(`VIDEO_TEAR_BORDER=1`). Inget färgbidrag ingår i poängen. Nya klyftor
använder jämviktsarv för hastighet och Flow-regeln för färg.
Ingen startdelning tvingas fram.

Tudelning får upp till hälften av de tidiga bytena. Refract får upp till
en fjärdedel längs kanter längre än 8 px med quasi_line() eller
rörelsediskrepans över 0,75. Återstående platser kan användas för delning
inuti trigoner. Senare bildstyrda byten har sin vanliga regel. Om ingen
av de sex billigaste stjärnorna kan decimeras söker försöksläget vidare
till första genomförbara kandidat. Varje lyckad introduktion kostar
en borttagen nod. I births.csv betecknar tear en tudelning, flow en
Refract-delning och temporal en delning inne i en trigon.

### Kontroll av korta kanter i Yellbighorn

Efter sekvensstudien körs `bash scripts/video-hygiene-study.sh`,
`python3 scripts/video-layers-render.py --hygiene` och
`python3 scripts/video-hygiene-view.py`. Jämförelsen finns i
`data/video-sequences/yellbighorn/hygiene/index.html`.
Den återanvänder de första 150 rutorna och känslig tudelning. Efter
bildanpassningen får varje inre nod försöka gå samman med en inre granne
högst 0,35 px bort utan konturveto, förutsatt att stjärnan förblir giltig.
Nodantalet återställs med interpolerade mittpunkter på kanter över 8 px
med prioritet för quasi_line(). Dessa extra byten heter hygiene i births.csv.
Sekvensstudiens ursprungliga sex referenser använder VIDEO_SKIP_HYGIENE=1.

### Lokal intervention vid hjortens bakdel

Kör `bash scripts/video-elk-branch.sh` efter sekvensstudien och sedan
`python3 scripts/video-elk-view.py`. Öppna `data/elk-branch/index.html`.
Visaren kontrollerar att alla exporter från ruta 0 till och med 230 är
byteidentiska med den arkiverade känsliga körningen. Vi kör om samma
historik med samma DIS-observationer för att bevara även internt tillstånd.

Från ruta 231 jämförs fem fortsättningar. Originalparet har tidigare
kantval och saknar separat hygien. Det andra paret använder sektorkanter
och hygien. En femte körning med tidigare kantval och hygien isolerar
kantvalets effekt. Inom varje par avvisar den ena körningen förslag på
tudelning i området 140 ≤ x < 190 och 230 ≤ y < 300 före transport
under ruta 231–248. Området är valt från tidigare observerade delningar.
Lediga platser kan användas av andra förslag. Därmed mäts hela följden
av att avstå från lokala tudelningar, inklusive omfördelning av noder.
Det lokala RGB-felet jämför den nedsamplade mesh-renderingen med
källbilden inom samma rektangel.

Sektorkantvalet följer den närmaste kanten i vinkel per halvlinje bland
utgående line()-kanter och språng i hörnhastighet över 0,75 px per steg.
Kanten måste ha positiv projektion på halvlinjen. Saknas en sådan gräns
på ena sidan uteblir tudelningen. Färgsektorns inflytande mäts fortfarande
mot den ideala separationslinjen. Det tidigare kantvalet finns kvar för
videoreferenser via VIDEO_LEGACY_CUT=1.
Ett andra, i efterhand valt mätområde 185 ≤ x < 215 med samma y-intervall
täcker den yttre siluetten vid ruta 248. Rektanglarna överlappar med 5 px.
Varken avståndet till siluetten eller dess temporala koherens mäts direkt.

### Fritt nodantal och spårning av tudelningar

Efter sekvensstudien körs följande från repots rot med ledig katalog
`data/population`.

```bash
bash scripts/video-population.sh
python3 scripts/video-layers-render.py --population
python3 scripts/video-population.py
```

Öppna `data/population/index.html`. Yellbighorn följs i 150 rutor från
början och Yellelk i 92 rutor från den tidigare kontrollens ruta 200.
Startmeshen är gemensam inom varje klipp. Känslig tudelning, närmaste
geometriska kant, jämviktsarv, 8 px Refract och DIS med punktmodell E
används i alla tre körningarna. I VIDEO_POPULATION=fixed kopplas
födelser till sammanslagningar och de sena bildstyrda bytena är kvar.
I contour återstår födelser genom tudelning och Refract. I free får
även trigoner delas inuti. Båda fria lägena stänger av cheapStar och
recycle och återför inga noder efter hygienen. Gränsen för antalet
tidiga ingrepp per ruta är oförändrad. Korta kanter från inre noder
på högst 0,35 px slås samman med Consec tills ett helt svep är utan
sammanslagningar. Ingen förkontroll kräver att stjärnan går att
sammanfoga utan flippar. counts.txt anger förväntat nodantal per
export och kontrolleras även när meshen laddas för rendering.

pairs.csv följer varje delning före och efter transport samt efter
optimering. lineage.csv anger gemensam kant, antal färg- och
rörelsesektorer på vardera sidan och eventuell förlust av P eller Q.
P är den logiska ursprungsnoden. Om en ny delning sker följer vi
fortsättningen av den befintliga noden. Om P eller Q slås samman
med en annan nod som källa upphör mätningen. En senare sammanslagning
där en av dem är destination följs även om Consec byter objekt i minnet.

Relativ fart är normen av differensen mellan förflyttningsvektorerna
under själva transporten. En sticka har längsta sida över 8 px och
förhållande mellan längsta sida och tillhörande höjd över 20.
Andelen stickor med en tät parkant summeras över alla bildrutor
efter starten. Bara en direkt gemensam kant under 1 px mellan två
fortfarande spårade halvor räknas. Måttet fångar inte indirekta
effekter på närliggande trigoner. Jämförelsen vid ålder 30 använder
bara par vars födelser ligger minst 30 steg före sista rutan.

### Kinetisk Refract och stoppad transport

Kör `bash scripts/video-edge-study.sh`, `python3 scripts/video-layers-render.py --edges`
och `python3 scripts/video-edge-view.py` efter populationsstudien. Öppna
`data/kinetic-refract/index.html`. Visaren använder den tidigare varianten
free med trigondelning som referens och kontrollerar att samtliga exporter
i mixed är byteidentiska med tidigare contour.

Alla nya försök har fritt nodantal och ersätter aldrig en nod på annan plats.
Refract väljer mittpunkter på kanter längre än 8 px. F kräver quasi_line()
och K kräver att hastighetssprångets kvadratiska medelvärde, uttryckt som
RMS längs kanten, överstiger 0,75 px per steg. I mixed räcker F eller K.
I motion krävs K och i color krävs F. I color prioriteras längd, annars
längd gånger 0,35 plus det vid 4 klippta hastighetssprånget inom parentes,
alltså `length * (0.35 + min(jump, 4))`. Två villkor kan uppfyllas samtidigt.
Extra behåller mixed och tillåter därefter fler K-delningar inom den
återstående tidiga budgeten. edges.csv loggar positionen före transport,
klassificeringen och om den extra kvoten använts.

blocked.csv registrerar en rad per inre nod och bildruta med minst 0,1 px
föreslagen transport och noll nettoförflyttning under transporten. Fältet
reasons samlar avvisningsorsaker med bitvis OR över alla försök. 1 anger
bildrand, 2 dubbelarea i [0,1], 4 fler än en korsning, 8 olämplig kontakt
eller saknad granne, 16 för liten eller ogiltig ersättningstrigon.
En orsak som uppträder när steget halverats behöver inte vara den som
stoppade det första försöket. Loggen gäller före gradientkorrigeringen.

### Förval för fortsatta videoförsök

**Prov mot data** (`observed`) utan normalvillkor är förvalet vid
fritt nodantal, konturbaserade födslar och E med nollrumsanpassning.
Kortkantssammanslagning är fortsatt separat. `star` (Medel + normaler)
och `paired` (Språng för båda) finns kvar för uttryckliga jämförelser.
De följande historiska studierna anger sina lägen explicit.

Efter studien av kinetisk Refract kan en ny standardkörning göras med

```sh
export STUDY_ROOT=$(mktemp -d "$PWD/data/run-XXXXXXXX")
bash scripts/video-consec-study.sh
python3 scripts/video-layers-render.py --default
unset STUDY_ROOT
```

Utan STUDY_ROOT används `data/consec-study`. Om standardkörningen
redan finns skapar spåraren en ny underkatalog och skriver ut sökvägen.
Använd då den utskrivna sökvägen som STUDY_ROOT vid rendering.
Vid direkt körning av spåraren kan VIDEO_RULE väljas explicit.
VIDEO_DECIMATE behålls för äldre kontroller.

### Fri Consec och aktivitetsfilter

Efter studien av kinetisk Refract, kör följande från repots rot med nya
utdatakataloger. Baslinjen mixed hämtas från föregående studie.

```sh
MODES="area transport full open active" bash scripts/video-consec-study.sh
python3 scripts/video-layers-render.py --consec
python3 scripts/video-edge-view.py --consec
```

Öppna `data/consec-study/index.html`. Yellbighorn omfattar 150 rutor
från start och Yellelk 92 från ruta 200 vid 30 fps. Alla använder
punktmodell E, fritt nodantal och F + K med 8 px utan trigondelning.

VIDEO_CONSEC styr den nativa studien. Tom sträng ger den äldre kontrollen.
Ändringarna nedan är kumulativa.

* area tar bort areamarginalen på 0,5 px² och indraget vid bildranden.
* transport låter Consec utföra hela flipkedjor under transporten.
* full utför även provsteg under anpassningen med Consec. Kostnaden
  mäts på berörda trigoner och ett förkastat steg återställs.
* open kräver positiv orientering vid DDT i stället för 1,5 px².
  Detta är förvalet vid VIDEO_PURE med VIDEO_POPULATION=contour.
* active kör open med changedOnly. Ett ändrat RGB-värde vid ett
  pixelcentrum i någon incident trigon räcker för aktiv nod. Filtrerade
  noder saknar transportförslag och ingår därför inte i stoppade noder.

En sticka har längsta sida över 8 px och höjd under 5 procent av sidan.
Visaren markerar samma tre hörnpositioner oberoende av ordning från och med
tionde observationen i följd. Positionerna jämförs före avrundning för
visning. Måttet följer varken identiteter eller stickor som rör sig.
Från tionde flödesrutan är medelantalet sådana stillastående stickor per
ruta i mixed, open och active 214,9 / 38,4 / 41,4 för Yellbighorn och
184,1 / 19,5 / 89,7 för Yellelk. De fria körningarna kan få olika nodantal.

### Punktmodell E med ytanpassning i nollrummet

Efter Consec-studien körs följande från repots rot med nya utdatakataloger.

```sh
MODES=nullspace bash scripts/video-consec-study.sh
python3 scripts/video-layers-render.py --nullspace
for tool in video-nullspace-test video-nullspace-audit; do
    g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include "scripts/$tool.cpp" .wasm-build/fit/*.o -o ".wasm-build/fit/$tool"
done
.wasm-build/fit/video-nullspace-test
for variant in open nullspace; do
    (cd "data/consec-study/yellbighorn/$variant" && ../../../../.wasm-build/fit/video-nullspace-audit > horn.csv)
done
python3 scripts/video-edge-view.py --consec
```

Öppna `data/consec-study/index.html#nullspace`. Båda varianterna börjar
med samma initial.qua. VIDEO_NULLSPACE=1 kompletterar RGB från ruta noll,
vid provsteg, vid färganpassning och efter sammanslagningar. Hastigheterna
behåller sin tidigare modell. Aktivitetsfiltret är avstängt.

Punktanpassningens faktiska förutsägelser hålls fasta. För varje kanal
minimeras det integrerade kvadratfelet mot pixelkvadraterna inom [0,1]³.
Utan pixelcentrum används hela ytlösningen. Med ett centrum återstår
ett plan klippt av kuben, med flera kollineära centrum ett linjesegment.
Tre icke-kollineära centrum låser alla tre hörnvärden. Före lagring
kontrolleras oförändrade punktvärden inom 1e-9. Export till .qua kan
fortfarande kvantisera färg.

Hornmåtten räknar trigoner vars tyngdpunkt är i den fasta rektangeln
x=115–305 och y=75–250 från övre vänstra hörnet. Färgstark betyder att
skillnaden mellan största och minsta RGB-kanal överstiger 80 av 255 i
minst ett hörn. Detta är en indikator för just det här motivet. Varje
förekomst räknas en gång per bildruta. På ruta 75–149 sjönk antalet
från 2928 till 3. Långa stickor gick från 6019 till 5165, korta med
samma sid-/höjdförhållande från 7573 till 7516. Kantlängd styr
kortkantshygienen i båda försöken oberoende av kontur.

### Konturbaserad decimering efter bildanpassningen

Kör efter nollrumsstudien, med samma startmesh och fria nodantal.
Behåll de tidigare katalogerna. För nya jump och normal körs följande.

```sh
MODES="jump normal" bash scripts/video-consec-study.sh
python3 scripts/video-layers-render.py --decimate
for variant in jump normal; do
    (cd "data/consec-study/yellbighorn/$variant" && ../../../../.wasm-build/fit/video-nullspace-audit > horn.csv)
done
python3 scripts/video-edge-view.py --consec
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-decimate-test.cpp .wasm-build/fit/*.o -o .wasm-build/fit/video-decimate-test
for clip in yellbighorn yellelk; do
    (cd "data/consec-study/$clip/normal" && ../../../../.wasm-build/fit/video-decimate-test)
done
```

Öppna `data/consec-study/index.html#decimate`. Varje bildruta efter
startbilden får ett svep över inre noder. Före och efter svepet slås
korta kanter ihop till dess att inga fler tillåtna finns inom 0,35 px.
De sammanslagningarna är oberoende av konturer. Randnoder ingår inte som
kandidater. Consec tar noden till närmaste granne och hanterar flipparna.

Båda tilläggen kräver att Femtons can_merge_star godkänner hörnfärger
och färgytans normaler. Alla incidenta kanter måste dessutom sakna
färgkontur i båda riktningarna. Rörelsen anpassas på nytt från det
aktuella flödet på kandidatens nuvarande trigoner. VIDEO_DECIMATE=jump
skyddar språng över 0,75 px per bildruta både vid noden och som RMS
över hela kanten. VIDEO_DECIMATE=normal lägger till ett test av
normalerna för v_x och v_y var för sig. En bildrutas förflyttning ger
höjden i pixlar. Varje kants två enhetsnormaler medelvärdesbildas och
normaliseras. Deras areaviktade medel ger referensriktningen, med
samma cosinuströskel som för färg. Dessa två val är experimentella.

decimation.csv skiljer på kortkantssammanslagningar, färggodkända
kandidater, respektive rörelseveto och utförda decimeringar. En nod kan
prövas igen nästa ruta. Visaren kontrollerar nodbalansen mot births.csv
och counts.txt. Hornmåtten använder samma fasta bildutsnitt som ovan.

### Trigondelning efter punktanpassning

Språng (jump) är referensen. Kör efter decimeringsstudien i nya kataloger.

```sh
MODES="speed colorlimit relaxed rgb flow both combined flowfine bothfine combinedfine" bash scripts/video-consec-study.sh
python3 scripts/video-layers-render.py --interior
python3 scripts/video-layers-render.py --fine
python3 scripts/video-layers-render.py --combinedfine
for variant in speed colorlimit relaxed rgb flow both combined flowfine bothfine combinedfine; do
    (cd "data/consec-study/yellbighorn/$variant" && ../../../../.wasm-build/fit/video-nullspace-audit > horn.csv)
done
python3 scripts/video-edge-view.py --interior
g++ -std=c++17 -O3 -fopenmp -Iwasm/src -Iwasm/include scripts/video-residual-test.cpp .wasm-build/fit/*.o -o .wasm-build/fit/video-residual-test
for clip in yellbighorn yellelk; do
    (cd "data/consec-study/$clip/jump" && ../../../../.wasm-build/fit/video-residual-test)
done
```

Öppna `data/consec-study/interior.html`. speed höjer bara
VIDEO_MERGE_SPEED från 0,75 till 1,5 px per bildruta. colorlimit
(VIDEO_RELAX_COLOR) höjer Merge ΔE från 3 till 5, gränsen för
färgkontur från 3 till 6 och färgens normalvinkel till 10° från
acos(0,996), cirka 5,1°. Referensen för vinkeln är stjärnans
areaviktade medelnormal för respektive kanal. relaxed kombinerar dessa
två ändringar. De gäller bara under decimeringen. Rörelsenormaler
används inte i Språng. Kortkantshygienen behåller 0,35 px.

De äldre tidiga trigondelningarna använde skillnader i flöde på en fast
skala. Här mäts i stället felet mot målbilden och det bakåtriktade
DIS-fältet efter första korrigeringspasset i varje övergång. Båda använder
samma pixelcentrum som E. För n observationer blir färgfelet RMSE över
3n komponenter i skalan 0–255. Rörelsefelet är roten ur medelvärdet av
vektorfelets kvadrerade längd. Trigoner utan observationer får noll poäng.

VIDEO_INTERIOR kan vara rgb, flow eller both. För varje aktivt attribut
med fel e och gräns L är poängen n gånger max(0, (e/L)² − 1). Den högsta
av de två poängen styr rangordningen. L är 12 för RGB och 0,75 px per
bildruta för rörelse. flowfine och bothfine sänker VIDEO_INTERIOR_SPEED
till 0,20. combined förenar relaxed med both vid 0,75. combinedfine gör samma sak vid 0,20.

Tudelning och Refract har förtur. De återstående platserna i bildrutans
budget går till positiva poäng, högst en ny nod per ursprunglig trigon.
Femtons split delar i tyngdpunkten, ärver förälderns attribut och följs
av omedelbar anpassning av de tre trigonerna. Senare pass och hygien
får ändra resultatet. Modellen rangordnar befintligt fel utan att
förutsäga hur stor förbättring själva delningen ger. interior.csv
registrerar positionen vid födseln, felen och poängen. Rörelsekurvan
i visaren mäter hur väl den slutliga meshen återger DIS i varje ruta.

### Gemensam decimeringsregel för färg och rörelse

Referensen är combinedfine från trigondelningsstudien. Endast regeln
för decimering byts. Kortkantssammanslagning sker separat. Alla
kandidater är inre noder och målet är närmaste granne.

```sh
MODES="star paired crease observed guarded" bash scripts/video-consec-study.sh
python3 scripts/video-layers-render.py --rules
python3 scripts/video-layers-render.py --observed
for v in star paired crease observed guarded; do
    (cd "data/consec-study/yellbighorn/$v" && ../../../../.wasm-build/fit/video-nullspace-audit > horn.csv)
done
python3 scripts/video-edge-view.py --rules
```

Öppna `data/consec-study/rules.html`. I alla fem försök har både
färg och rörelse veto. Rörelsen anpassas till målbildens bakåtriktade
DIS-fält före svepet. De tre första reglerna behöver därefter bara
hörnattribut och positioner. Consec överför dem vid sammanslagning.

* star kräver att varje hörn vid noden ligger nära det areaviktade
  medelvärdet i respektive metrik (5 färgenheter och 1,5 px/ruta).
  Vikten är summan av trigonens och föregående trigons area.
  Normalvillkoret gäller båda attributen. Inget separat kantveto ingår.
* paired testar språng vid noden och RMS längs varje incident kant,
  högst 6 färgenheter respektive 1,5 px/ruta. För färg interpoleras
  skillnaderna mellan hörn i Femtons färgmetrik linjärt. Detta är en
  approximation till att mäta den RGB-interpolerade färgen längs kanten
  i en icke-linjär metrik.
* crease är paired med normalvillkor för båda fälten.
* observed prövar verklig sammanslagning med Consec. Samma pixelcentrum
  ska tillhöra de berörda trigonerna före och efter. Båda ytorna passas
  om med samma startvärdesprincip och punktmodell E. Ökningen av summan
  kvadrerade fel får vara högst 3 × 12² för RGB i skalan 0–255 och
  0,20² för rörelsevektorer i px/ruta. Det är en total tolerans per
  ingrepp, motsvarande en observation vid trigondelningens felgräns.
  Ett tomt observationsunderlag ger noll kostnad. Provets topologi
  återställs och en godkänd sammanslagning upprepas med identitetslogg.
* guarded är observed med normalvillkor för båda fälten.

Normalvillkoret avser varje komponent separat. De två normalerna
vid varje kant medelvärdesbildas och normaliseras. Varje sådan
riktning måste ligga inom 10° från deras areaviktade medelriktning.
Färgens höjdskala följer Femton. Rörelsehöjden är en bildrutas
förflyttning. Visarens rörelsefel mäter överensstämmelse med DIS,
som är en skattning av bildrörelsen.
