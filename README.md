# Instagram media downloader

Download public Instagram posts, reels, and share links into `downloads/`.

## Web gallery with Docker

```bash
docker compose up --build -d
```

Open <http://localhost:38420>. Set `INSTA_EXTRACT_PORT` before starting Compose
to use another host port. Click **Add links** in the bottom right, paste up to
eight links, then click **Extract media**. The gallery shows existing files,
uses a still frame as the preview for each video, and refreshes when a job
finishes. The `downloads/` directory is mounted into the container, so files
remain available after a restart. View downloader errors with
`docker compose logs insta-extract`.

The gallery can be installed as a PWA from a supporting browser's install
menu. The app shell and media images viewed in the browser are cached for
offline viewing; downloading new links requires a connection. Localhost works
for installation. If you serve the app from another device over a network,
use HTTPS for PWA installation and service worker support.

The Compose port is bound to localhost. To make the gallery available on your
network, change the port mapping in `compose.yml`.

## Command line

```bash
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.txt
.venv/bin/python download.py URL [URL ...]
```

Use `-o DIR` to choose another directory. Each post gets its own folder. The
script downloads all photos and videos in a carousel and skips files that are
already present. Public links work without an Instagram login.
