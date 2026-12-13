#!/usr/bin/env python3
"""Download photos and videos from Instagram post, reel, and share links."""

import argparse
import re
from pathlib import Path
from urllib.parse import urlparse

import instaloader
import requests

from previews import ensure_previews


def shortcode_from_url(url: str) -> str:
    parsed = urlparse(url)
    if parsed.scheme not in {"http", "https"} or parsed.hostname not in {
        "instagram.com", "www.instagram.com"
    }:
        raise ValueError("expected an instagram.com URL")
    if parsed.path.startswith("/share/"):
        with requests.get(url, stream=True, timeout=20) as response:
            response.raise_for_status()
            parsed = urlparse(response.url)
    match = re.fullmatch(r"/(?:p|reel|tv)/([A-Za-z0-9_-]+)/?", parsed.path)
    if not match:
        raise ValueError("link does not resolve to an Instagram post or reel")
    return match.group(1)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("urls", nargs="*", help="Instagram links to download")
    parser.add_argument("--text", help="Text containing Instagram links")
    parser.add_argument("-o", "--output", type=Path, default=Path("downloads"))
    args = parser.parse_args()

    urls = list(args.urls)
    if args.text:
        urls += [url.rstrip(".,;)]}") for url in re.findall(
            r"https?://(?:www\.)?instagram\.com/[^\s<>\"']+", args.text
        )]
    if not urls:
        parser.error("provide at least one Instagram link")
    if len(urls) > 8:
        parser.error("up to eight links can be downloaded at once")

    args.output.mkdir(parents=True, exist_ok=True)
    loader = instaloader.Instaloader(
        dirname_pattern=str(args.output / "{target}"),
        download_video_thumbnails=False,
        save_metadata=False,
        post_metadata_txt_pattern="",
    )
    failed = 0
    for url in urls:
        try:
            shortcode = shortcode_from_url(url)
            post = instaloader.Post.from_shortcode(loader.context, shortcode)
            loader.download_post(post, target=shortcode)
            failed += ensure_previews(args.output / shortcode)
        except (ValueError, requests.RequestException, instaloader.exceptions.InstaloaderException) as exc:
            print(f"Could not download {url}: {exc}")
            failed += 1
    return 1 if failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
