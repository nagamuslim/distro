# libc++ / libc++abi / libunwind 22.1.8 (static, wasm exceptions, threads) for wasm32-linux-musl, from the Ubuntu devel orig tarball (llvm-toolchain-22).
# Needs clang-19 (stock, via wasmcc). libc++ warns "only supports Clang 20 and later" with 19: it builds and passes the guest tests, but is not an officially supported pairing.
# The orig tarball is 187 MiB and unpacks to about 2 GiB: keep >= 4 GiB free.
NAME=libcxx; VERSION=22.1.8; SRC_URL=http://archive.ubuntu.com/ubuntu/pool/main/l/llvm-toolchain-22/llvm-toolchain-22_22.1.8.orig.tar.xz
SRC_SHA256=b49b9277aef97616320b2da259e1f8174c65b0ce2fbe2e8629644a97693402fe   # sha256 computed locally; the signed Sources index lists sha512 f1ad4c8b...0b0c6 and it matched
LICENSE="Apache-2.0 WITH LLVM-exception"; DESCRIPTION="LLVM C++ standard library, C++ ABI library and unwinder (static, -fwasm-exceptions)"; DEPENDS=""; INSTALL_DEP=1
configure() {
  rm -rf "$BUILD"; mkdir -p "$BUILD"; cd "$BUILD"
  printf '#!/bin/bash\nexec wasmcc -x c++ "$@"\n' > wasmcxx; chmod +x wasmcxx
  # -fdeclspec: libunwind's _LIBUNWIND_EXPORT is __declspec(dllexport) on non-ELF targets (wasm objects are not ELF) and stock clang rejects it without this flag.
  EH="-fwasm-exceptions -mexception-handling -fdeclspec"; export WASMCC_NO_DEPS=1
  cmake -G Ninja -S "$SRC/runtimes" -B . -DCMAKE_BUILD_TYPE=Release -DCMAKE_SYSTEM_NAME=Linux -DCMAKE_SYSTEM_PROCESSOR=wasm32 \
    -DCMAKE_C_COMPILER="$KIT/bin/wasmcc" -DCMAKE_CXX_COMPILER="$BUILD/wasmcxx" -DCMAKE_C_COMPILER_WORKS=ON -DCMAKE_CXX_COMPILER_WORKS=ON -DCMAKE_TRY_COMPILE_TARGET_TYPE=STATIC_LIBRARY \
    -DCMAKE_AR=/usr/bin/llvm-ar-19 -DCMAKE_RANLIB=/usr/bin/llvm-ranlib-19 -DCMAKE_C_FLAGS="-Os $EH" -DCMAKE_CXX_FLAGS="-Os $EH" -DCMAKE_ASM_FLAGS=-Os -DCMAKE_INSTALL_PREFIX=/ \
    -DLLVM_ENABLE_RUNTIMES="libunwind;libcxxabi;libcxx" -DLLVM_INCLUDE_TESTS=OFF -DLLVM_ENABLE_PER_TARGET_RUNTIME_DIR=OFF -DLLVM_DEFAULT_TARGET_TRIPLE=wasm32-unknown-linux-musl \
    -DLIBCXX_HAS_MUSL_LIBC=ON -DLIBCXX_ENABLE_SHARED=OFF -DLIBCXX_ENABLE_STATIC=ON -DLIBCXX_INCLUDE_TESTS=OFF -DLIBCXX_INCLUDE_BENCHMARKS=OFF -DLIBCXX_USE_COMPILER_RT=OFF \
    -DLIBCXX_ENABLE_THREADS=ON -DLIBCXX_HAS_PTHREAD_API=ON -DLIBCXX_ENABLE_LOCALIZATION=ON -DLIBCXX_ENABLE_FILESYSTEM=ON -DLIBCXX_CXX_ABI=libcxxabi \
    -DLIBCXX_ENABLE_STATIC_ABI_LIBRARY=ON -DLIBCXX_ENABLE_ABI_LINKER_SCRIPT=OFF \
    -DLIBCXXABI_ENABLE_SHARED=OFF -DLIBCXXABI_ENABLE_STATIC=ON -DLIBCXXABI_USE_LLVM_UNWINDER=ON -DLIBCXXABI_USE_COMPILER_RT=OFF -DLIBCXXABI_INCLUDE_TESTS=OFF \
    -DLIBCXXABI_ENABLE_THREADS=ON -DLIBCXXABI_HAS_PTHREAD_API=ON -DLIBCXXABI_ENABLE_STATIC_UNWINDER=ON \
    -DLIBUNWIND_ENABLE_SHARED=OFF -DLIBUNWIND_ENABLE_STATIC=ON -DLIBUNWIND_INCLUDE_TESTS=OFF -DLIBUNWIND_USE_COMPILER_RT=OFF -DLIBUNWIND_ENABLE_THREADS=ON
}
build()   { cd "$BUILD"; WASMCC_NO_DEPS=1 ninja -j"$JOBS"; }
install() { cd "$BUILD"; rm -rf "$STAGE"; DESTDIR="$STAGE" ninja install; }
post_install() { flatten_usr; cd "$STAGE"; rm -rf share/libc++ lib/libc++.modules.json include/mach-o; find . -empty -type d -delete; }
test_prepare() { for t in t1 t2; do wasmc++ -Os "$RECIPE_DIR/$t.cpp" -o $t; done; }   # compiled against the freshly installed deps/ copy (depinstall runs before test)
TEST_DATA=(t1=/root/t1 t2=/root/t2)
TEST_CMDS=('chmod +x /root/t1 /root/t2; /root/t1 > /tmp/o1; echo T1_EXIT=$?; cat /tmp/o1; /root/t2 > /tmp/o2; echo T2_EXIT=$?; cat /tmp/o2; grep -q "caught: boom 7" /tmp/o1 && grep -q "thread 5" /tmp/o1 && grep -q libcxx-test2-ok /tmp/o2 && echo libcxx-ok')
BUILD_DEPS=""  # kit libraries (recipe dir names) this build links against; CI rebuilds it only when one of them changes. "" = none
