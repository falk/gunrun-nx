# The gunrun-nx build environment: devkitA64 with libnx, deko3d, uam and zlib, and a compiler for the PC tool that reads
# the ROM sets.
# Holds no source and no game files: docker/build.sh mounts the checkout at run time.
FROM devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282

RUN apt-get update \
 && apt-get install -y --no-install-recommends cmake ninja-build python3 ca-certificates g++ zlib1g-dev \
 && rm -rf /var/lib/apt/lists/*

# The UI library needs GCC 16, newer than the base's. The package server is often slow, so retry.
RUN set -eu; ok=0; \
    for try in 1 2 3 4 5 6; do \
      if dkp-pacman -Syu --noconfirm --needed --disable-download-timeout \
           devkitA64 devkita64-gcc libnx deko3d uam switch-cmake switch-zlib; then ok=1; break; fi; \
      echo "package download failed (try $try), retrying"; sleep 15; \
    done; \
    test "$ok" = 1; \
    dkp-pacman -Scc --noconfirm; \
    test "$(/opt/devkitpro/devkitA64/bin/aarch64-none-elf-gcc -dumpversion | cut -d. -f1)" -ge 16

ENV HOME=/tmp
ENV DEVKITPRO=/opt/devkitpro
ENV PATH="/opt/devkitpro/devkitA64/bin:/opt/devkitpro/tools/bin:${PATH}"
WORKDIR /work
