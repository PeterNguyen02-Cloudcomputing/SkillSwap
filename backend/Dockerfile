FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive
WORKDIR /app

RUN apt-get update && apt-get install -y --no-install-recommends \
    g++ make libmysqlclient-dev libasio-dev libssl-dev wget ca-certificates \
    && rm -rf /var/lib/apt/lists/*

COPY . .

RUN test -f include/crow_all.h || \
    wget -qO include/crow_all.h https://github.com/CrowCpp/Crow/releases/latest/download/crow_all.h

RUN make

EXPOSE 8080
CMD ["./skillswap_server"]