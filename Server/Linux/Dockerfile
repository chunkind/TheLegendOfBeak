FROM ubuntu:24.04 AS build
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends g++ cmake ninja-build libprotobuf-dev protobuf-compiler python3 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY ServerCore/ ServerCore/
COPY Common/*.h Common/VillageMap.cpp Common/
COPY Server/Common/ Server/Common/
COPY Server/Linux/ Server/Linux/
RUN cmake -S Server/Linux -B /build -G Ninja -DCMAKE_BUILD_TYPE=Release && cmake --build /build -j 3

FROM ubuntu:24.04
RUN apt-get update && DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends libprotobuf32t64 && rm -rf /var/lib/apt/lists/* \
    && mkdir /saves && chown 10001:10001 /saves
WORKDIR /game
COPY --from=build /build/beak-server .
COPY Resources/Data/ Resources/Data/
COPY Resources/Tilemap/ Resources/Tilemap/
ENV BEAK_SAVE_DIR=/saves
USER 10001:10001
EXPOSE 8989/tcp
ENTRYPOINT ["/game/beak-server", "--bind=0.0.0.0"]
