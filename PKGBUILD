pkgname=natived3d12
pkgver=0.1.0
pkgrel=1
pkgdesc='Experimental native Linux D3D12 and DXGI runtime with a Wine .exe launcher'
arch=('x86_64')
url='https://github.com/22kkuba11/NativeD3D12'
license=('unknown')
depends=('libdrm' 'qt6-base' 'wine')
makedepends=('cmake' 'pkgconf')
source=()
sha256sums=()

build() {
    cmake -S "$startdir" -B "$srcdir/build" \
        -DCMAKE_BUILD_TYPE=Release \
        -DNATIVED3D12_BUILD_TESTS=ON \
        -DNATIVED3D12_BUILD_GUI=ON
    cmake --build "$srcdir/build" --parallel
}

check() {
    ctest --test-dir "$srcdir/build" --output-on-failure
}

package() {
    DESTDIR="$pkgdir" cmake --install "$srcdir/build"
}
