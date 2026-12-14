# Maintainer: pbalee
#
# Helyi építés a repó klónjából:
#   git clone https://github.com/pbalee/flipclock-hack
#   cd flipclock-hack
#   makepkg -si
pkgname=flipclock-hack
pkgver=0.2.0
pkgrel=1
pkgdesc="Flip clock screensaver hack for xscreensaver/wxscreensaver (Hungarian date, name days, weather)"
arch=('x86_64' 'aarch64' 'i686' 'armv7h')
url="https://github.com/pbalee/flipclock-hack"
license=('MIT')
depends=('cairo' 'libx11' 'fontconfig' 'curl')
makedepends=('pkgconf')
optdepends=('wxscreensaver: képernyőkímélő Waylanden (GNOME, KDE, sway...)'
            'xscreensaver: képernyőkímélő X11 alatt'
            'ffmpeg: videós háttér és nem PNG fényképek (JPG, WEBP...)'
            'ttf-dejavu: jól olvasható alapbetűtípus')
source=()
sha256sums=()

build() {
    cd "$startdir"
    make clean
    make
}

package() {
    cd "$startdir"
    make DESTDIR="$pkgdir" PREFIX=/usr install
    install -Dm644 LICENSE "$pkgdir/usr/share/licenses/$pkgname/LICENSE"
    install -Dm644 README.md "$pkgdir/usr/share/doc/$pkgname/README.md"
}
