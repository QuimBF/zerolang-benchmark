FROM ubuntu:24.04
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev make && rm -rf /var/lib/apt/lists/*
ADD --checksum=sha256:163157e831984df62d3690da4a25bdd789a3ddd3797da9fbf669ca565401544d --chmod=755 https://github.com/vercel-labs/zerolang/releases/download/v0.14.0/zero-linux-x64 /usr/local/bin/zero
WORKDIR /bench
COPY . .
# -march=native: build the image on the machine that runs it.
RUN make all
USER nobody
ENTRYPOINT ["build/bench", "build"]
