# syntax=docker/dockerfile:1.7
FROM debian:trixie-slim AS builder
RUN apt-get update && apt-get install -y --no-install-recommends build-essential cmake ninja-build curl ca-certificates unzip pkg-config libcurl4-openssl-dev libmbedtls-dev zlib1g-dev libsqlite3-dev libsodium-dev nlohmann-json3-dev libmongoc-dev python3
WORKDIR /src
COPY . .
ARG JOBS=1
ARG SDK_SHA256
RUN --mount=type=secret,id=sdk0,required=true \
    --mount=type=secret,id=sdk1,required=true \
    --mount=type=secret,id=sdk2,required=true \
    --mount=type=secret,id=sdk3,required=true \
    --mount=type=tmpfs,target=/sdk \
    cat /run/secrets/sdk0 /run/secrets/sdk1 /run/secrets/sdk2 /run/secrets/sdk3 > /sdk/source.zip && \
    echo "$SDK_SHA256  /sdk/source.zip" | sha256sum -c - && \
    bash build-zip.sh /sdk/source.zip && rm -rf /src/vendor/cppgram-2.0.0-*
FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates libcurl4t64 libmbedcrypto16 libsqlite3-0 libsodium23 libmongoc-1.0-0t64 ffmpeg yt-dlp speedtest-cli && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY --from=builder /src/build/shizumusic .
COPY --from=builder /src/vendor/ntgcalls/lib/libntgcalls.so lib/
COPY lang/ lang/
COPY assets/ assets/
COPY LICENSE NOTICE.md ./
RUN mkdir data downloads && chown 10001:10001 data downloads
ENV HOME=/tmp
USER 10001:10001
EXPOSE 10000
ENTRYPOINT ["/app/shizumusic"]
