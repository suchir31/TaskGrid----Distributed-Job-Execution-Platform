FROM ubuntu:24.04 AS build
RUN apt-get update && apt-get install -y --no-install-recommends build-essential cmake && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY CMakeLists.txt ./
COPY include include
COPY src src
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release && cmake --build build -j

FROM ubuntu:24.04
COPY --from=build /src/build/taskgrid-scheduler /usr/local/bin/
COPY --from=build /src/build/taskgrid-worker /usr/local/bin/
EXPOSE 8080
