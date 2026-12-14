# Flip óra – képernyőkímélő hack Linuxra

A [Flip óra](https://github.com/pbalee/flipclock) Android-alkalmazás PC-s változata: lapozós („flip”) óra magyar dátummal, névnappal és időjárással.

Háromféleképpen használható:

- **[wxscreensaver](https://github.com/pbalee/wxscreensaver)** hackként, Waylanden (GNOME, KDE, sway…);
- az eredeti **xscreensaver** hackjeként, X11 alatt;
- **önálló programként**, ablakban vagy teljes képernyőn, asztali óraként.

![Előnézet](docs/preview.jpg)

## Funkciók

- **Színek:** a kártya, a számok, a feliratok és a háttér színe bármilyen `#RRGGBB` kóddal megadható, a kártyák **fedettsége** (áttetszősége) pedig csúszkával állítható.
- **Lapozós számkártyák** átforduló animációval. Fekvő képernyőn a számok egymás mellett, álló képernyőn egymás alatt vannak.
- **12/24 órás** mód, **másodpercek** (kisebb kártyán), **dátum** magyarul.
- **Információs sáv** a kártyák alatt:
  - a település, az időjárás magyarul, egy rajzolt időjárás-ikon,
  - a hőmérséklet és a napi max/min,
  - a dátum és a **névnap**.
  - A szövegek mindig beférnek a helyükre.
- **Hátterek:**
  - egyszínű, színátmenetes, **fénykép** (PNG; JPG, WEBP stb. ffmpeg-gel);
  - **videó**: rövid, ismétlődő MP4 (vagy bármi, amit az ffmpeg ismer), hang nélkül, a képernyőhöz vágva, állítható sötétítéssel;
  - animált: csillagos ég, hóesés, sarki fény, buborékok, tavaszi virágszirmok, eső, szentjánosbogarak, naplemente, hullócsillagok, őszi levelek, téli fények;
  - **Hónap szerint** (ez az alapértelmezett): magától a hónaphoz illő jelenetet választja.
- **Szilveszteri tűzijáték** január 1-jén éjfélkor, egy percig, „Boldog új évet!” felirattal.
- **Beégés elleni védelem:** az óra percenként pár képpontot elmozdul.
- **Időjárás** az ingyenes [Open-Meteo](https://open-meteo.com) szolgáltatásból, kulcs és regisztráció nélkül. Félóránként frissül. Az utolsó adatot a `~/.cache/flipclock-hack/` mappába menti, így a képernyőkímélő minden indulásakor azonnal megjelenik.

## Telepítés (Arch Linux)

```bash
git clone https://github.com/pbalee/flipclock-hack
cd flipclock-hack
makepkg -si
```

A csomag tartalma:

| Fájl | Szerepe |
|---|---|
| `/usr/lib/xscreensaver/flipclock` | maga a hack |
| `/usr/share/xscreensaver/config/flipclock.xml` | a beállítások leírása (ebből épül a beállító felület) |
| `/usr/bin/flipclock` | indító az önálló használathoz |
| `/usr/share/applications/flipclock.desktop` | menübejegyzés („Flip óra”) |

Függőségek: `cairo`, `libx11`, `fontconfig`, `curl`. Ezek egy asztali Archon általában már fent vannak.
A videós háttérhez és a nem PNG fényképekhez az **`ffmpeg`** is kell (`sudo pacman -S ffmpeg`).

### Más disztribúción

```bash
# Debian/Ubuntu: sudo apt install build-essential pkg-config libcairo2-dev libx11-dev curl
make
sudo make install          # PREFIX=/usr, a hack a /usr/lib/xscreensaver mappába kerül
```

Ha a rendszered a hackeket máshol tartja (pl. `/usr/libexec/xscreensaver`), add meg:

```bash
sudo make install HACKDIR=/usr/libexec/xscreensaver
```

## Beállítás

### wxscreensaver (Wayland)

1. Telepítés után indítsd el a wxscreensaver beállításait (menü: *wxscreensaver*, vagy `wxscreensaver --settings`).
2. A listában megjelenik a **Flip óra**. Válaszd ki.
3. Állítsd be, amit szeretnél: háttér (akár videó), színek (a listából, vagy egyéni `#RRGGBB` kóddal), település az időjáráshoz, névnap stb.
4. Az előnézet gombbal kipróbálhatod.

A wxscreensaver a telepített XML leíróból automatikusan felismeri a hacket, nincs más teendő.

### xscreensaver (X11)

Az xscreensaver csak azokat a hackeket mutatja, amelyek szerepelnek a programlistájában. Nyisd meg a `~/.xscreensaver` fájlt (ha még nincs, egyszer indítsd el az `xscreensaver-settings` programot és mentsd el), és a `programs:` részbe vegyél fel egy sort:

```
programs:                                                                     \
  "Flip óra"  flipclock -root -city "Budapest"                              \n\
  ...a többi hack...
```

Utána az `xscreensaver-settings` listájában kiválasztható. A beállításokat itt a parancssorban adhatod meg (lásd lent).

### Önálló óraként

```bash
flipclock                         # ablakban
flipclock -fullscreen             # teljes képernyőn
flipclock -city Szeged -seconds   # időjárással, másodpercekkel
```

A menüben **Flip óra** néven is megtalálod, a „Teljes képernyőn” művelettel együtt.

Billentyűk az önálló ablakban:

| Billentyű | Hatás |
|---|---|
| `F11` vagy `f` | teljes képernyő be/ki |
| `t` | tűzijáték kipróbálása |
| `q` vagy `Esc` | kilépés |

## Parancssori kapcsolók

| Kapcsoló | Jelentés |
|---|---|
| `-window-id ID` | rajzolás egy meglévő ablakba (a wxscreensaver így indítja) |
| `-root` | gyökérablak vagy az `$XSCREENSAVER_WINDOW` ablak (xscreensaver) |
| `-fullscreen` | saját ablak teljes képernyőn |
| `-12` / `-24` | 12 vagy 24 órás formátum (alap: 24) |
| `-seconds` | másodpercek mutatása |
| `-no-date` | dátum elrejtése |
| `-font NÉV` | betűtípus fontconfig-névvel, pl. `"DejaVu Sans"` (alap: `Sans`) |
| `-no-bold` | nem félkövér számok |
| `-card-color #RRGGBB` | kártya színe |
| `-digit-color #RRGGBB` | számok színe |
| `-card-alpha 0.1..1` | kártyák fedettsége (alap: 1 = nem áttetsző) |
| `-text-color #RRGGBB` | feliratok színe: dátum, névnap, település, időjárás (alap: fehér) |
| `-background TÍPUS` | `monthly` (alap), `solid`, `gradient`, `photo`, `video`, `stars`, `snow`, `aurora`, `bubbles`, `petals`, `rain`, `fireflies`, `sunset`, `meteors`, `leaves`, `winterlights` |
| `-bg-color #RRGGBB` | egyszínű háttér, illetve a színátmenet felső színe |
| `-bg-color2 #RRGGBB` | a színátmenet alsó színe |
| `-photo FÁJL` | fénykép háttér (PNG; más formátum ffmpeg-gel) |
| `-video FÁJL` | ismétlődő videó háttér (ffmpeg kell) |
| `-photo-dim 0..0.8` | a fénykép vagy videó sötétítése (alap: 0.35) |
| `-city NÉV` | település az időjáráshoz |
| `-no-weather` | időjárás kikapcsolása |
| `-no-nameday` | névnap kikapcsolása |
| `-no-fireworks` | szilveszteri tűzijáték kikapcsolása |
| `-fireworks-test` | tűzijáték azonnal, kipróbáláshoz |
| `-no-burn-in` | beégés elleni elmozdítás kikapcsolása |
| `-fps N` | képkocka/másodperc (alap: 30) |

Példa videós háttérre: `flipclock -fullscreen -video ~/Videók/tabortuz.mp4 -photo-dim 0.3`

A videót az `ffmpeg` játssza le a háttérben, legfeljebb kb. Full HD felbontásban, a beállított képkockaszámmal (`-fps`). Nagyobb kijelzőn a program nagyítja fel.

## Hibaelhárítás

- **Nincs időjárás:** ellenőrizd, hogy meg van-e adva a település, és hogy van-e internet. Próbáld ki: `flipclock -city "Budapest"`. Az első adat pár másodperc múlva jelenik meg.
- **A hack hibakimenete wxscreensaver alatt:** `~/.cache/wxscreensaver/flipclock.log`.
- **Nem jelenik meg a videó vagy a JPG kép:** ellenőrizd, hogy telepítve van-e az `ffmpeg`, és hogy a fájl elérési útja helyes-e (teljes útvonallal add meg).
- **Csúnya betűk:** telepíts egy jó betűtípust (pl. `ttf-dejavu` vagy `inter-font`), és add meg a `-font` kapcsolóval.

## Fejlesztés

```
code/
├── main.c          – X11 ablak, kapcsolók, fő ciklus
├── render.c        – kártyák, lapozás, információs sáv, névnap
├── backgrounds.c   – hátterek és évszakos jelenetek
├── fireworks.c     – tűzijáték
├── weather.c       – Open-Meteo (curl), gyorsítótár, időjárás-ikonok
├── video.c         – videós háttér és képbetöltés ffmpeg-gel
├── util.c          – segédfüggvények
├── flipclock.h
└── namedays.h      – magyar névnaptár
```

Egy képkocka PNG-be menthető X nélkül is, ami fejlesztéskor hasznos:

```bash
make && ./flipclock -snapshot proba.png -size 1920x1080 -background sunset
```

## Változások

- **0.2.2:** Lapozáskor nem látszik át az előző szám (áttetsző kártyáknál sem).
- **0.2.1:** Áttetsző kártyák (`-card-alpha`) és külön feliratszín (`-text-color`).
- **0.2.0:** Videós háttér (ismétlődő MP4, ffmpeg), JPG/WEBP fényképek, egyéni `#RRGGBB` színek a beállításokban.
- **0.1.0:** Első változat.

MIT licenc.
