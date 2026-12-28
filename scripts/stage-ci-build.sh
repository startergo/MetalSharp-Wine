#!/bin/zsh
# Turn the wine-arm64-dev artifact of .github/workflows/i386-macos.yml into dist/, ready for sign-app.sh, so that a
# CI build can be tested on a Mac. For testing only: no Mullion, no WineMetalGL, no licenses, no archive.
# Run it from a separate checkout, not one with an install/ or deps/ of its own.
#   stage-ci-build.sh <wine-arm64-dev.tar.xz>
#   BUNDLE_ID=... SIGN_IDENTITY=... PROFILE=... sign-app.sh
set -e
ROOT=${ROOT:-${0:A:h:h}}
D=$ROOT/dist/${NAME:-metalsharp-wine-17.0-arm64}
T=${1:?usage: stage-ci-build.sh wine-arm64-dev.tar.xz}
[[ ! -e $ROOT/install && ! -e $ROOT/deps/prefix ]] || { echo "$ROOT has a build of its own"; exit 1; }
rm -rf $D; mkdir -p $D
W=$(mktemp -d); trap 'rm -rf $W' EXIT
tar -xf $T -C $W
rsync -a $W/install/ $D/
P=$W/deps/prefix
rsync -a --include='*.dylib' --exclude='*' $P/lib/ $D/lib/
rsync -a --include='*.dylib' --exclude='*' $P/lib/gstreamer-1.0/ $D/lib/gstreamer-1.0/
mkdir -p $D/tests; cp $W/tests/bin/*.exe $D/tests/

# Where the build was made: the absolute rpath configure gave the loader ends in /deps/prefix/lib
B=$(otool -l $D/lib/wine/aarch64-unix/ntdll.so $D/lib/wine/aarch64-unix/wine | awk '/LC_RPATH/{getline; getline; print $2}' | grep '/deps/prefix/lib$' | head -1)
[[ -n $B ]] || { echo "no build rpath found"; exit 1; }

# The same as package.sh's loop: references become @rpath, absolute rpaths go, binaries are signed again
for f in $(find $D -type f \( -name '*.dylib' -o -name '*.so' -o -perm -u+x \)); do
  file -b $f | grep -q Mach-O || continue
  case $f in
    $D/lib/wine/aarch64-unix/wine) want=@executable_path/../.. ;;
    $D/lib/wine/aarch64-unix/*)    want=@loader_path/../.. ;;
    $D/lib/gstreamer-1.0/*)        want=@loader_path/.. ;;
    $D/bin/*)                      want=@executable_path/../lib ;;
    *)                             want=@loader_path ;;
  esac
  args=()
  id=$(otool -D $f | sed -n 2p)
  [[ $id == $B/* ]] && args+=(-id @rpath/${id#$B/})
  [[ $id == ${B%/deps/prefix/lib}/install/* ]] && args+=(-id @rpath/${id:t})   # FEX's unix libraries
  for dep in $(otool -L $f | tail -n +2 | awk '{print $1}' | grep "^$B/"); do args+=(-change $dep @rpath/${dep#$B/}); done
  for rp in $(otool -l $f | awk '/LC_RPATH/{getline; getline; print $2}'); do [[ $rp == /* ]] && args+=(-delete_rpath $rp); done
  otool -l $f | grep -q "path $want " || args+=(-add_rpath $want)
  (( $#args )) && install_name_tool $args $f 2>/dev/null
  codesign -f -s - $f 2>/dev/null
done
mkdir -p $ROOT/toolchain/mingw-shims   # env.sh fills it from the toolchain, which signing doesn't need
mv $D/bin/wine $D/bin/wine-launcher   # the name sign-app.sh expects
echo "staged: $D"
