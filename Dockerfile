FROM debian:bookworm-slim AS build
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY server.c ./
COPY vendor/fio-stl.h ./vendor/fio-stl.h
RUN gcc -std=gnu11 -O1 -pthread server.c -lm -o server

FROM ghcr.io/astral-sh/uv:0.13.10 AS uv

FROM python:3.12-slim
WORKDIR /app
ENV PYTHONUNBUFFERED=1 LISTEN_ADDR=0.0.0.0:3000 \
    UV_PYTHON_DOWNLOADS=never PATH="/app/.venv/bin:$PATH"
RUN apt-get update && apt-get install -y --no-install-recommends ffmpeg \
    && rm -rf /var/lib/apt/lists/*
COPY --from=uv /uv /uvx /usr/local/bin/
COPY pyproject.toml uv.lock ./
RUN uv sync --frozen --no-dev
COPY --from=build /app/server ./server
COPY download.py ./
COPY previews.py ./
COPY web ./web
RUN mkdir -p downloads
EXPOSE 3000
CMD ["sh", "-c", "python3 previews.py downloads && exec ./server"]
