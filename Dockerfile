FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY server.c ./
COPY vendor/fio-stl.h ./vendor/fio-stl.h
RUN gcc -std=gnu11 -O1 -pthread server.c -lm -o server

FROM python:3.12-slim
WORKDIR /app
ENV PYTHONUNBUFFERED=1 LISTEN_ADDR=0.0.0.0:3000
RUN apt-get update && apt-get install -y --no-install-recommends ffmpeg \
    && rm -rf /var/lib/apt/lists/*
COPY requirements.txt ./
RUN pip install --no-cache-dir -r requirements.txt
COPY --from=build /app/server ./server
COPY download.py ./
COPY previews.py ./
COPY web ./web
RUN mkdir -p downloads
EXPOSE 3000
CMD ["sh", "-c", "python3 previews.py downloads && exec ./server"]
