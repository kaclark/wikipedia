FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends build-essential curl ca-certificates libzim-dev libsqlite3-dev libsodium-dev libxml2-dev clang-14 lld-14 && rm -rf /var/lib/apt/lists/*
WORKDIR /build
ARG FACIL_REV=983fbecaf4ec3397c945e0125068478be4415ed4
RUN curl -fsSL --retry 3 https://raw.githubusercontent.com/facil-io/cstl/$FACIL_REV/fio-stl.h -o fio-stl.h && \
    echo '7597141fdbef6f80839d521670931d2dd38659d16f5752f09f748525e4725c46  fio-stl.h' | sha256sum -c -
COPY src/server.c src/app.h ./
RUN gcc -O2 -c server.c -o server.o -pthread
COPY src/ ./
RUN clang-14 --target=wasm32 -Oz -mbulk-memory -nostdlib -Wl,--no-entry -Wl,--allow-undefined -Wl,--strip-all client.c -o client.wasm
RUN g++ -std=c++17 -O2 -c archive.cpp && \
    gcc -std=gnu11 -O2 -Wall -Wextra -I/usr/include/libxml2 -c app.c reader.c library.c reading.c
COPY public/ public/
# Include the compiled Wasm in the bundle fingerprint. A new revision bypasses
# old HTTP cache entries even while the previous service worker controls the tab.
RUN sed -i "s|@CLIENT_WASM@|$(base64 -w0 client.wasm)|" public/host.js && \
    revision="$(sha256sum public/* | sha256sum | cut -c1-16)" && \
    sed -i "s/@ASSET_VERSION@/$revision/g" public/offline.html public/sw.js public/manifest.json && \
    gcc -std=gnu11 -O2 -Wall -Wextra -DASSET_VERSION=\"$revision\" -c pages.c && \
    g++ -o reader *.o -lzim -lxml2 -lsqlite3 -lsodium -pthread -lm

FROM debian:bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends libzim8 libsqlite3-0 libsodium23 libxml2 && \
    rm -rf /var/lib/apt/lists/* && mkdir /data && chown 10001:10001 /data
WORKDIR /app
COPY --from=build /build/reader .
COPY --from=build /build/public/ public/
COPY --from=build /build/client.wasm public/
USER 10001:10001
EXPOSE 9332
CMD ["./reader"]
