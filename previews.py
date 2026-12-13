"""Create still-image posters for downloaded videos."""

import argparse
import subprocess
from pathlib import Path


def ensure_previews(folder: Path) -> int:
    videos = sorted(path for path in folder.rglob("*") if path.suffix.lower() in {".mp4", ".webm"})
    failures = 0
    for video in videos:
        poster = video.with_name(video.name + ".poster.jpg")
        if poster.exists() and poster.stat().st_mtime >= video.stat().st_mtime:
            continue
        temporary = poster.with_name(poster.name + ".tmp.jpg")
        for second in ("0.5", "0"):
            command = ["ffmpeg", "-hide_banner", "-loglevel", "error", "-y",
                       "-ss", second, "-i", str(video), "-frames:v", "1",
                       "-vf", "scale=720:-2", "-q:v", "3", str(temporary)]
            try:
                subprocess.run(command, check=True, capture_output=True, timeout=30)
                if temporary.exists() and temporary.stat().st_size:
                    temporary.replace(poster)
                    print(f"Created poster: {poster}")
                    break
            except (OSError, subprocess.CalledProcessError, subprocess.TimeoutExpired):
                pass
            temporary.unlink(missing_ok=True)
        else:
            print(f"Could not create poster for {video}")
            failures += 1
    return failures


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("folder", type=Path, nargs="?", default=Path("downloads"))
    args = parser.parse_args()
    raise SystemExit(1 if ensure_previews(args.folder) else 0)
