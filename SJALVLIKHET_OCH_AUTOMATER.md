# Självlikhet, geometri och automater i Femton

**Kan en del av en kontur likna helheten, och kan den likheten i sig ge upphov till rörelse?**

En gren i en trädkrona kan dela sig på ungefär samma sätt som hela trädet. En lång kontur kan böja sig på ett sätt som återkommer i ett litet utsnitt av samma kurva. Två till synes olika nät kan också svara likartat när man sätter dem i rörelse. Det är tre olika slags likhet. I Femton kan vi undersöka dem på samma triangulering.

Den ursprungliga idén var att utnyttja att bilden redan har en explicit geometri. Vi kan följa en kant, mäta hur den svänger, se var den förgrenar sig och läsa färgen på båda sidor. Bildoptimering är ett sätt att få ett sådant nät. En lika intressant utgångspunkt är ett ögonblick i en redan levande automat.

## Vad hör till geometrin?

En första invändning gällde påståendet att två likadana kurvor med olika antal noder är samma objekt, där den ena bara råkat samplas tätare. Det påståendet förutsätter att vi redan har bestämt vad som får räknas som geometri.

Om vi betraktar färg som ytterligare koordinater kan vi tänka på bilden som en Monge-yta. Med enbart ljushet får vi en höjd över bildplanet. Med hela färgen får vi exempelvis

$$
(x,y) \longmapsto (x,y,\alpha L^*,\alpha a^*,\alpha b^*).
$$

Två sträckor med samma projektion på bildplanet kan då ha olika längd och form. I Femton finns dessutom en viktig komplikation. Färgen hör till halvkanterna. Vid samma position kan två angränsande trianglar ge olika färgvärden. Vi får en **styckvis definierad yta med skarvar**. Ett medelvärde per nod kan sudda ut just den struktur vi vill förstå.

Det ger oss tre observationer att hålla isär.

- **Längs kanten** kan färgen förändras olika mycket på de två sidorna. Varje sida ger en egen väg i den utökade geometrin.
- **Tvärs över kanten** kan färgen göra ett språng. Språnget kan avgöra om kanten ingår i konturen.
- **Nodtätheten** berättar var processen har lagt sin upplösning. I ett bildoptimerat nät med given nodbudget kan en tätare region vara ett resultat av färgytans komplexitet. I en automat kan tätheten också bära spår av tidigare rörelser och delningar.

## Trianguleringshygien och en entydig bild

I [arbetsloggen den 20 oktober 2016](https://femton15.tumblr.com/post/152079193293/one-problem-with-the-triangulation-as-a-framework) skiljer Max mellan trianguleringens *schema*, som anger vilka instanser som är tillåtna, och dess *ramverk*, som anger hur instanser får förändras. Frågan om redundans ligger precis i gränslandet mellan dem.

En exakt delning av en linjärt färgad kant kan lämna färgytan oförändrad. Den nya noden ger oss en frihetsgrad för nästa rörelse. Om den sedan blir kvar utan att bidra till bilden kan dess blotta närvaro påverka framtida grannskap, diffusion och rörelse. **Hur mycket av en bilds framtid ska kunna bero på en osynlig redigeringshistoria?**

Ett starkt ideal för trianguleringshygien är att varje representerbar bild ska ha en entydig triangulering, bortsett från exempelvis nodernas numrering. För att pröva idealet behöver vi ange vad vi menar med samma bild. Här är en naturlig utgångspunkt samma kontinuerligt definierade färgfält inom varje region, med samma skarvar och färgspår på båda sidor. En pixelrendering vid en viss upplösning kan dölja ytterligare skillnader.

Arbetsloggen pekar på en viktig asymmetri. Vid delningen vet vi hur vi ska interpolera. Efter en tids rörelse kan den nya noden bära en böj, en skarv eller en egen färgvariation. Då måste vi först avgöra om något kan tas bort med bibehållen bild. I det tidigare arbetet med linjär interpolation fick diffusion jämna ut redan homogena regioner tills noder kunde avlägsnas. Här är det viktigt att skilja bildförändringen under diffusionen från den efterföljande förlustfria reduktionen.

### Härledbara stödkanter i den platta representationen

I Femtons tidigare platta rendering hade varje triangel en enda färg. En kant mellan två olika färger bar en bit av bildens kontur. Inom ett enfärgat område kunde man däremot byta diagonal i en konvex fyrhörning utan att påverka bilden. Här hade *constrained Delaunay triangulation* (CDT) en särskild roll i idén om en bijektiv representation.

Tänk bort alla stödkanter. Ur den idealiserade bilden kan vi läsa av regionernas färger, deras gränser och bildens rand. Om dessa bestämmer nodmängden och vilka segment som ska låsas, kan vi återskapa stödkanterna med CDT. **En stödkant behöver inte vara synlig för att vara härledbar ur det synliga.** Två geometriskt möjliga diagonaler kan ge samma rendering, medan bara den ena är tillåten enligt schemat.

Det finns två separata frågor om entydighet här.

1. **Vilka noder följer av bilden?** En extra nod mitt på en rak, oförändrad kontur kan inte avläsas ur färggränsen. Om sådana noder ska ingå behöver även deras placering följa en reproducerbar regel, exempelvis en bestämd indelning av hela sträckan mellan två urskiljbara hörn.
2. **Vilka stödkanter följer av noderna och de låsta segmenten?** Ett tillräckligt villkor för en unik plan CDT är att inga fyra noder ligger på samma cirkel. I exempelvis en kvadrat med låst rand är båda diagonalerna tillåtna. Där behövs en utslagsregel som kan återskapas ur bilden och som är oberoende av insättningsordningen. Se [Shewchuk, Delaunay Mesh Generation, avsnittet om CDT](https://people.eecs.berkeley.edu/~jrs/meshpapers/delnotes.pdf#page=46).

### Entydig representation och påverkan på rörelsen

Även en helt härledbar stödkant kan föra en impuls mellan två noder som ligger långt ifrån varandra längs konturen. Dess inverkan är då en följd av schemat. Det krävs ingen dold redigeringshistoria för att den ska uppstå.

En automat kan minska detta beroende genom att behandla hela färgsektorn mellan två konturstrålar som en enhet. Om en ny stödkant delar en sektor med öppningsvinkeln 90° i två kilar på 30° och 60° är sektorns totala vinkel fortfarande 90°. En regel som räknar varje kil som en röst ändrar däremot sektorns inflytande. Även en sektorbaserad regel kan påverkas indirekt när stödnätet styr senare flippar.

Med färggradienter kan två trianglar ha exakt samma färg längs hela sin gemensamma kant men olika färggradient tvärs över den. Kanten är då ett veck i färgytan. Ett diagonalbyte kan förändra bilden trots att färgsprånget är noll.

Femtons **constrained Delaunay** skyddar en kant om `line()` är sann i minst en av dess två riktningar. Detta gäller oavsett vilken konturregel som används för BFS. Även andra kanter kan vara skyddade. I [canvas.cpp](wasm/src/complex/canvas.cpp) prövar `quad_is_planar` både färgskillnaden vid kantens båda ändar mot Merge ΔE och överensstämmelsen mellan trianglarnas normaler i var och en av tre färgkanaler mot Merge cos. Om något test fallerar skyddas diagonalen mot Delaunay-byte. Normaltestet beror också på färgens höjdskala. Det är en lokal geometrisk tolerans, ingen garanti för ett visst maximalt bildfel efter bytet.

Konturklassningen är separat. Med `line_normal` avstängd kan en kant vara skyddad mot Delaunay-byte utan att räknas som kontur av BFS eller Refract. Med `line_normal` påslagen kan även normalveck ge konturer, då med en egen vinkeltröskel. Vilka kanter vi vill följa vid en självlikhetsanalys är därför en egen fråga.

### Ett försök som skiljer bilden från dess historia

Börja med två representationer av samma raka kontur med linjära färgspår. Anta att längden är 3,6 px och att Refract halverar kanter längre än 2 px. Den odelade konturen blir två kanter om 1,8 px. Om en tidigare redigering redan har satt en nod vid 1,2 px delas den återstående sträckan på 2,4 px i två. Resultatet blir tre kanter om 1,2 px. Båda uppfyller längdkravet. Ett BFS-steg når ändå 50 procent längre i det första nätet.

Pröva nu en regel för trianguleringshygien före Refract på båda näten. Jämför först näten, sedan deras BFS-grannskap och slutligen bilderna efter ett rörelsesteg. Håll övrigt tillstånd lika och interpolera eventuella hastigheter vid delningen.

Försöket skiljer två möjliga mål åt. Det starka målet är att båda näten ska få samma form och konnektivitet. Ett svagare mål är att de ska ge samma fortsatta bildförlopp. Om det senare räcker kan flera trianguleringar vara tillåtna även när bilden ensam ska bestämma den synliga utvecklingen.

## Tre sätt att leta efter självlikhet

### 1. Följ konturen

Utgå från en nod och följ kanter vars färgdiskrepans passerar en tröskel. Beroende på plats och tröskel möter vi allt från en enkel kedja via träd till en väv med många cykler.

| Struktur | Vad kan återkomma mellan skalor? |
| --- | --- |
| Kedja | Följden av signerade vridningsvinklar, böjarnas relativa längder och förhållandet mellan båglängd och ändpunktsavstånd |
| Träd | Antal grenar vid en delning, vinklar, längdkvoter och hur långt det är till nästa delning |
| Väv | Slingor, alternativa vägar, flaskhalsar och hur grannskapet växer med radien |

Ett BFS-träd är användbart för att upptäcka grannskapet. Spara även de kanter som sökningen utelämnar ur trädet. En förgrening kan annars vara en följd av sökordningen och en slinga kan försvinna helt.

En rak linje och en slingrande kurva av samma båglängd är intrinsiskt identiska som oförgrenade metriska grafer. För att upptäcka hur en böj återkommer i en större böj behöver vi också använda kurvans inbäddning i bildplanet.

### 2. Sänd ut en puls

Låt en enhet värme spridas från en nod. Tidigt syns den omedelbara omgivningen. Senare märks förgreningar, återvändsgränder och vägar som leder tillbaka. Diffusion ger på så sätt en kontinuerlig motsvarighet till våra BFS-grannskap.

En lokal signatur är hur mycket värme som finns kvar vid startpunkten vid olika tider, korrigerat för nodens massa. Vi kan dessutom följa **var i bildplanet** värmen hamnar. Två pulser med samma återkomstkurva kan breda ut sig längs helt olika former.

Jämför signaturer både mellan olika platser och mellan små och stora grannskap runt samma punkt. Spara skalfaktorn tillsammans med träffens styrka, vridning och position. Om en gren liknar helheten vid skala 1:3 är just den kvoten en del av fyndet.

### 3. Undersök vilka mönster nätet kan bära

Samma diffusionsprocess kan beskrivas med egenmoder. För en symmetrisk konturgraf kan vi lösa

$$
K\phi_k = \lambda_k M\phi_k,
$$

där $K$ beskriver förbindelsernas ledningsförmåga och $M$ nodernas massa. En mod avklingar som $e^{-\lambda_k t}$. I motsvarande vibrationsmodell är vinkelfrekvensen $\sqrt{\lambda_k}$. Egenvektorn visar vilka delar som rör sig tillsammans och vilka som är i motfas.

**Självlikhet i geometrin skulle kunna ge upphov till periodicitet i logaritmisk frekvens.** Om samma form återkommer med en bestämd längdkvot kan motsvarande frekvenser bilda en följd med återkommande kvoter. På en logaritmisk axel blir kvoterna avstånd.

Med ledning $1/\ell$ och massa proportionell mot längd ger en likformig förstoring med faktor $s$ en diffusionstid som växer med $s^2$ och en frekvens som sjunker med $1/s$. Den relationen beror på modellen. En oviktad graf med oförändrad konnektivitet märker över huvud taget inte att koordinaterna skalats om.

En spektral topp är en kandidat. Kontrollera om den återkommer i flera utsnitt och om den överlever jämförelser med omblandade kantlängder. En gemensam global period kan också saknas trots att det finns starka lokala likheter.

## Refract som utgångspunkt för framtida automater

**Trianguleringen ska hållas giltig under rörelsen. Refract är en central del av dynamiken.** Femtons kinetiska triangulering hanterar passager och kantflippar. Refract ger långa konturkanter nya noder. Vid delningen interpoleras färgspåren separat på var sida. Tillsammans uttrycker mekanismerna *the principle of visual retention*. En lokal förändring av nätet ska så långt möjligt bevara bilden i händelseögonblicket, samtidigt som den förändrar vad som kan hända därefter.

Detta motiverar ett praktiskt arbetsantagande. **På konturer där Refract hunnit verka kan vi pröva att behandla kantlängderna som ungefär lika i bildplanet.** Då kan antalet hopp fungera som ett billigt mått på båglängd. Ett BFS-djup blir en ungefärlig fysisk radie längs konturen, och en puls kan börja med samma ledningsförmåga på varje konturkant.

Antagandet går att precisera. Om en lång kant halveras upprepade gånger tills varje del är högst $h$, hamnar de färdigdelade delarna idealiskt i intervallet $h/2 < \ell \le h$. Vid en gräns på 2 px innebär det ungefär 1–2 px. Redan korta kanter kan vara betydligt kortare. Rörelse, flippar, ändrad konturstatus och ett enstaka Refract-pass kan också lämna längre kanter kvar.

Pröva därför förenklingen lokalt. Mät några kvantiler för aktiva konturkanters längd efter Refract. Jämför vilka noder som nås efter exempelvis åtta hopp med vilka som nås inom åtta lokala mediankantlängder. Använd viktade avstånd där skillnaden spelar roll. Antagandet gäller varken alla stödkanter i trianguleringen eller längder i den färglyfta geometrin.

## Från likhetsmått till automat

En möjlighet är att låta varje nod ha ett litet antal hypoteser om vilka andra platser den liknar. En hypotes innehåller en målnod, en vridning och en skalfaktor. Grannar kan överföra sina förslag till varandra. Om flera grannar förutsäger samma mål stärks hypotesen. Då kan större sammanhängande korrespondenser växa fram ur lokala beslut.

Det ger två grannskap att arbeta med. Det första består av närliggande noder längs konturen. Det andra består av platser på avstånd som liknar den lokala strukturen. En puls kan följa det första och ibland hoppa genom det andra. Själva processen när en överensstämmelse uppstår, konkurrerar och upplöses är värd att följa bild för bild.

Håll isär **vad automaten läser** och **vad den skriver**. Färgen kan styra kontur, delning, likhet och rörelse utan att en separat regel skriver nya färger. I ett första försök kan vi låta enbart konturvalet och Refract förmedla färgens inverkan. I ett andra kan vi även låta färgvariation längs konturen påverka likheten. Bevara bildens egen palett och lägg eventuella diagnostiska färger i en separat vy.

Nya noder kan ärva rörelse och matchningsförslag från kantens ändpunkter. Spara gärna föräldraparet och födelsesteget. Då kan vi senare undersöka om en struktur återkommer genom flera generationer av delningar, och om den uppmätta skalan kommer från motivet eller från Refracts egen halveringsregel.

## Ett första försök med få antaganden

Välj en levande kontur i Femton och följ den genom flera steg. Visa ett kort utsnitt ovanpå ett längre efter förflyttning, vridning och skalning. Rita samtidigt deras vridningsvinklar längs båglängden och deras lokala värmesignaturer. Behåll även dåliga träffar. De visar när den ena beskrivningen ser en likhet som den andra missar.

Det konkreta målet är att kunna peka på **vilken del som liknar vilken helhet, vid vilken skala, och hur länge förhållandet består medan nätet förändras**.

---

Tidigare försök och körinstruktioner finns i [konturstudiernas README](scripts/contour-lab/README.md). Motorns relevanta delar finns i [canvas.cpp](wasm/src/complex/canvas.cpp) för Refract, [complex.cpp](wasm/src/complex/complex.cpp) för kantdelning och [moveconsec.cpp](wasm/src/complex/moveconsec.cpp) för kinetiska flippar.
