# Insta Extract

A local gallery for public Instagram posts and reels. Paste share links or post
URLs; photos, videos, and video previews are saved in `downloads/`.

## Run the gallery

```bash
docker compose up -d --build
```

Open [localhost:38420](http://localhost:38420). Click **Add links** to extract
media. Tap a media tile to view it full screen; swipe to move between items.
The gallery can also be installed as a PWA from your browser's menu.

Set `INSTA_EXTRACT_PORT` to change the host port. The container keeps media in
`./downloads`; run `docker compose logs insta-extract` to inspect errors.

## Run the downloader directly

Install [uv](https://docs.astral.sh/uv/getting-started/installation/) and FFmpeg,
then run:

```bash
uv run --locked download.py 'https://www.instagram.com/share/...'
```

Pass more URLs to download up to eight at once. Use `-o DIR` for another output
directory. Public media requires no login.
