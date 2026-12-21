FROM debian:12-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends g++ libssl-dev libpq-dev
WORKDIR /src
COPY server server
RUN g++ -std=c++17 -O2 -Wall -Wextra -DUSE_POSTGRES -I/usr/include/postgresql -o zeroday server/main.cpp server/http.cpp server/db.cpp server/crypto.cpp -lpq -lcrypto -ldl -pthread

FROM debian:12-slim
RUN apt-get update && apt-get install -y --no-install-recommends libssl3 libsqlite3-0 libpq5 ca-certificates && rm -rf /var/lib/apt/lists/* \
    && useradd --system app && mkdir -p /app/data && chown app /app/data
WORKDIR /app
COPY --from=build /src/zeroday .
COPY public public
USER app
ENV PORT=10000
EXPOSE 10000
CMD ["./zeroday"]
