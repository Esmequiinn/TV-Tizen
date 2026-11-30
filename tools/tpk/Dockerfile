FROM --platform=linux/arm/v5 arm32v5/debian:buster-slim
RUN sed -i 's#deb.debian.org#archive.debian.org#g; /security/d' /etc/apt/sources.list && \
    apt-get -qq update && apt-get -qq install -y --no-install-recommends \
      gcc g++ make pkg-config file libgles2-mesa-dev libegl1-mesa-dev zlib1g-dev \
      ca-certificates && rm -rf /var/lib/apt/lists/*
ENV CFLAGS="-O2 -fPIC -march=armv7-a -mfloat-abi=softfp -mfpu=neon" \
    CXXFLAGS="-O2 -fPIC -march=armv7-a -mfloat-abi=softfp -mfpu=neon"
