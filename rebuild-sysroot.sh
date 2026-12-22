#!/bin/bash
# Rebuild kit/sysroot from pinned sources (only needed if the bundled sysroot is lost/outdated). ~5 min on 1 CPU.
set -e; KIT=$(cd "$(dirname "$0")" && pwd); W=${W:-/tmp/sysroot-build}; mkdir -p $W/llb; cd $W
for t in clang ld.lld wasm-ld llvm-ar llvm-nm llvm-objcopy llvm-objdump llvm-strip llvm-readelf llvm-ranlib; do ln -sf /usr/bin/$t-19 $W/llb/$t 2>/dev/null || ln -sf /usr/lib/llvm-19/bin/$t $W/llb/$t; done; export PATH=$W/llb:$PATH
git init -q musl && cd musl && git remote add origin https://github.com/tombl/musl && git fetch -q --depth 1 origin 637b0d25dafa7e4740357f25fb0b5e3949f1ed1f && git checkout -q FETCH_HEAD
patch -p1 -s < $KIT/patches/0001-stdio-write-skip-empty-iov.patch; patch -p1 -s < $KIT/patches/0002-default-thread-stack-1MiB.patch
printf 'ARCH=wasm32\nprefix=%s/sysroot\nsyslibdir=%s/sysroot\nCFLAGS=-Os\n' $W $W > config.mak; make -j2 >/dev/null; make install-libs install-headers >/dev/null; cd ..
need=""; for t in rsync flex bison bc; do command -v $t >/dev/null || need="$need $t"; done
[ -z "$need" ] || { [ "$(id -u)" = 0 ] && SUDO= || SUDO=sudo; $SUDO apt-get install -y -qq $need >/dev/null; }   # only what is missing; sudo when not root (CI runners)
git init -q linux && cd linux && git remote add origin https://github.com/tombl/linux && git fetch -q --depth 1 origin d1911fddcb0169823f16089daf4bb6a904515f36 && git checkout -q FETCH_HEAD
make ARCH=wasm HOSTCC=gcc headers_install INSTALL_HDR_PATH=$W/khdr >/dev/null; cp -rn $W/khdr/include/* $W/sysroot/include/; echo "new sysroot at $W/sysroot  (copy over $KIT/sysroot)"
