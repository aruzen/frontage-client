"""Download verified official ComfyUI/model files into an isolated local directory."""
import argparse
import concurrent.futures
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import threading
import time
import urllib.error
import urllib.request

PRINT_LOCK = threading.Lock()


def report(message):
    with PRINT_LOCK:
        print(message, flush=True)


def digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def download(root, item, extractor, downloader=None):
    target = (root / item["path"]).resolve()
    if not target.is_relative_to(root):
        raise ValueError("Download target escapes installation directory")
    target.parent.mkdir(parents=True, exist_ok=True)
    if target.exists():
        if target.stat().st_size != item["size"] or digest(target) != item["sha256"]:
            raise ValueError(f"Existing file differs from manifest: {target}")
        report(f"Verified existing: {item['name']}")
    else:
        partial = target.with_name(target.name + ".partial")
        if downloader:
            separator = "&" if "?" in item["url"] else "?"
            url = item["url"] + separator + f"frontage={time.time_ns()}"
            report(f"Resuming with parallel transfers: {item['name']}")
            subprocess.run([
                str(downloader), "--no-conf=true", "--continue=true", "--auto-file-renaming=false",
                "--file-allocation=none", "--max-connection-per-server=8", "--split=8", "--min-split-size=16M",
                "--max-tries=8", "--retry-wait=3", "--connect-timeout=30", "--timeout=60",
                "--check-integrity=true", f"--checksum=sha-256={item['sha256']}",
                "--summary-interval=30", "--console-log-level=warn", "--show-console-readout=false",
                f"--dir={partial.parent}", f"--out={partial.name}", url,
            ], check=True)
        elif partial.with_name(partial.name + ".aria2").exists():
            raise RuntimeError("An aria2 control file exists; use --downloader to resume parallel transfers")
        for attempt in range(4):
            try:
                offset = partial.stat().st_size if partial.exists() else 0
                if offset > item["size"]:
                    raise ValueError(f"Partial download is too large: {partial}")
                if offset < item["size"]:
                    headers = {"User-Agent": "Frontage-local-art-setup/1.0"}
                    if offset:
                        headers["Range"] = f"bytes={offset}-"
                    # Cache-busting avoids expired CDN signatures on resumed Hugging Face downloads.
                    separator = "&" if "?" in item["url"] else "?"
                    request = urllib.request.Request(item["url"] + separator + f"frontage={time.time_ns()}", headers=headers)
                    with urllib.request.urlopen(request, timeout=60) as response:
                        if offset and response.status != 206:
                            offset = 0
                        elif offset and not response.headers.get("Content-Range", "").startswith(f"bytes {offset}-"):
                            raise ValueError("Unexpected resumed byte range")
                        next_report = time.monotonic()
                        with partial.open("ab" if offset else "wb") as output:
                            while chunk := response.read(4 * 1024 * 1024):
                                output.write(chunk)
                                offset += len(chunk)
                                if time.monotonic() >= next_report:
                                    report(f"{item['name']}: {offset / item['size']:.1%} ({offset / 1e9:.2f}/{item['size'] / 1e9:.2f} GB)")
                                    next_report = time.monotonic() + 20
                if partial.stat().st_size != item["size"]:
                    raise OSError("Incomplete download")
                if digest(partial) != item["sha256"]:
                    raise ValueError(f"SHA256 mismatch: {partial}")
                partial.rename(target)
                report(f"Downloaded and verified: {item['name']}")
                break
            except (OSError, urllib.error.URLError) as error:
                if attempt == 3:
                    raise
                report(f"Retry {attempt + 1}, {item['name']}: {error}")
                time.sleep(2 * (attempt + 1))
    if item.get("extract"):
        marker = root / "ComfyUI_windows_portable" / ".frontage-verified-release"
        if not marker.exists():
            report("Extracting ComfyUI portable...")
            subprocess.run([extractor, "x", str(target), f"-o{root}", "-aos", "-bso0", "-bsp0"], check=True)
            marker.write_text(item["sha256"] + "\n", encoding="utf-8")
            report("ComfyUI portable extracted")
    return {"path": str(target), "sha256": item["sha256"], "size": item["size"]}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", type=Path)
    parser.add_argument("--workers", type=int, default=3)
    parser.add_argument("--downloader", type=Path)
    args = parser.parse_args()
    manifest = json.loads(Path(__file__).with_name("local-models.json").read_text(encoding="utf-8"))
    root = (args.root or Path(manifest["install_root"])).resolve()
    downloader = args.downloader or root / "tools/aria2-1.37.0-win-64bit-build1/aria2c.exe"
    if not downloader.is_file():
        if args.downloader:
            raise FileNotFoundError(downloader)
        downloader = None
    extractor = shutil.which("7z") or "C:/Program Files/7-Zip/7z.exe"
    if not Path(extractor).is_file():
        raise FileNotFoundError("7-Zip is required to extract the official portable archive")
    root.mkdir(parents=True, exist_ok=True)
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as pool:
        futures = [pool.submit(download, root, item, extractor, downloader) for item in manifest["files"]]
        verified = [future.result() for future in concurrent.futures.as_completed(futures)]
    receipt = {"release": manifest["comfyui_release"], "sources": manifest["sources"], "files": verified}
    (root / "frontage-local-art-install.json").write_text(json.dumps(receipt, ensure_ascii=False, indent=2), encoding="utf-8")
    report(f"Local art environment installed: {root}")


if __name__ == "__main__":
    main()
