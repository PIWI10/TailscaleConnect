#!/usr/bin/env bash
# Dans le conteneur : compile, passe les tests, fabrique le .deb et le programme de banc. Sources en /src (lecture seule), sortie en /out.
set -euo pipefail
mkdir /tmp/t && cd /src
tar c --exclude='build*' --exclude=.deps linux shared tailrtc web tests scripts LICENSE | tar x -C /tmp/t
cd /tmp/t
cmake -S linux -B b -G Ninja -DCMAKE_BUILD_TYPE=Release > /out/cmake.log 2>&1 &
cmake -S linux -B bb -G Ninja -DCMAKE_BUILD_TYPE=Release -DTSCONNECT_BANC_ESSAI=ON -DTAILREMOTE_BUILD_TESTS=OFF > /out/cmake-banc.log 2>&1
wait $!
cmake --build b > /out/compilation.log 2>&1 || { grep -E "error|FAILED" /out/compilation.log | head -20; exit 1; }
cmake --build bb --target tailremote > /out/compilation-banc.log 2>&1 || { grep -E "error|FAILED" /out/compilation-banc.log | head; exit 1; }
grep -E "warning:" /out/compilation.log | head || true
ctest --test-dir b -j8 > /out/ctest.log 2>&1 || { tail -20 /out/ctest.log; exit 1; }
grep "tests passed" /out/ctest.log
cp bb/tailscaleconnect-banc /out/
linux/packaging/tailscaleconnect/deb.sh b/tailscaleconnect "${VERSION:-0.0.0}" /out
