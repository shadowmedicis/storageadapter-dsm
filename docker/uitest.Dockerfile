# UI harness image: dev image + headless Chromium for screenshots of the interface.
FROM sta-dsm-dev
RUN apt-get update && apt-get install -y --no-install-recommends chromium fonts-liberation fonts-dejavu-core \
    && rm -rf /var/lib/apt/lists/*
