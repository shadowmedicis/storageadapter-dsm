# Native development image: engine tests, simulated adapters, UI tooling (runs on the host
# architecture). Same base as UPS Insight (upsi-dsm-dev) and CrystalDiskInfo for DSM.
FROM debian:12-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
      g++ make python3 ca-certificates xxd file curl procps util-linux xz-utils \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /src
