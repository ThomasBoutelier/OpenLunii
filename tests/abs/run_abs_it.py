#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""Integration test suite for Audiobookshelf client against a real ABS container."""

import argparse
import hashlib
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

PINNED_IMAGE = (
    "ghcr.io/advplyr/audiobookshelf"
    "@sha256:2a75a62a6f03133ec03a9464f925269fb97c9ccc2d044a469641d79297cf10ed"
)


def log(msg):
    print(f"[abs-it] {msg}", flush=True)


def check_tool(name):
    if shutil.which(name) is None:
        raise RuntimeError(f"Required tool not found on PATH: {name}")


def find_free_port():
    with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def file_sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        while chunk := f.read(65536):
            h.update(chunk)
    return h.hexdigest()


def generate_media(temp_dir):
    """Generate audio files using ffmpeg for book and podcast libraries."""
    check_tool("ffmpeg")
    media_dir = os.path.join(temp_dir, "media")
    book_dir = os.path.join(media_dir, "books", "Ada Lovelace", "Analytical Engine")
    podcast_dir = os.path.join(media_dir, "podcasts", "Computing Pioneers")
    os.makedirs(book_dir, exist_ok=True)
    os.makedirs(podcast_dir, exist_ok=True)

    # 1. Book chapter metadata
    meta1_path = os.path.join(temp_dir, "meta1.txt")
    with open(meta1_path, "w", encoding="utf-8") as f:
        f.write(
            ";FFMETADATA1\n"
            "title=Analytical Engine\n"
            "artist=Ada Lovelace\n"
            "album=Analytical Engine\n"
            "[CHAPTER]\n"
            "TIMEBASE=1/1000\n"
            "START=0\n"
            "END=2000\n"
            "title=Introduction\n"
        )
    meta2_path = os.path.join(temp_dir, "meta2.txt")
    with open(meta2_path, "w", encoding="utf-8") as f:
        f.write(
            ";FFMETADATA1\n"
            "title=Analytical Engine\n"
            "artist=Ada Lovelace\n"
            "album=Analytical Engine\n"
            "[CHAPTER]\n"
            "TIMEBASE=1/1000\n"
            "START=0\n"
            "END=2000\n"
            "title=The Algorithm\n"
        )

    book_file1 = os.path.join(book_dir, "01.mp3")
    book_file2 = os.path.join(book_dir, "02.mp3")

    cmd1 = [
        "ffmpeg", "-y", "-loglevel", "error",
        "-f", "lavfi", "-i", "sine=frequency=440:duration=2.0",
        "-i", meta1_path, "-map_metadata", "1",
        "-id3v2_version", "3",
        "-metadata", "title=Chapter 1: Introduction",
        "-metadata", "track=1/2",
        "-metadata", "artist=Ada Lovelace",
        "-metadata", "album=Analytical Engine",
        "-c:a", "libmp3lame", "-b:a", "64k",
        book_file1,
    ]
    cmd2 = [
        "ffmpeg", "-y", "-loglevel", "error",
        "-f", "lavfi", "-i", "sine=frequency=880:duration=2.0",
        "-i", meta2_path, "-map_metadata", "1",
        "-id3v2_version", "3",
        "-metadata", "title=Chapter 2: The Algorithm",
        "-metadata", "track=2/2",
        "-metadata", "artist=Ada Lovelace",
        "-metadata", "album=Analytical Engine",
        "-c:a", "libmp3lame", "-b:a", "64k",
        book_file2,
    ]
    subprocess.run(cmd1, check=True)
    subprocess.run(cmd2, check=True)

    # 2. Podcast episodes
    pod_files = []
    freqs = [440, 550, 660]
    for i in range(1, 4):
        ep_path = os.path.join(podcast_dir, f"episode{i}.mp3")
        cmd_ep = [
            "ffmpeg", "-y", "-loglevel", "error",
            "-f", "lavfi", "-i", f"sine=frequency={freqs[i-1]}:duration=2.0",
            "-id3v2_version", "3",
            "-metadata", f"title=Episode {i}",
            "-metadata", f"track={i}/3",
            "-metadata", "artist=Ada Lovelace",
            "-metadata", "album=Computing Pioneers",
            "-c:a", "libmp3lame", "-b:a", "64k",
            ep_path,
        ]
        subprocess.run(cmd_ep, check=True)
        pod_files.append(ep_path)

    log("Generated test audio files (book: 2 chapters, podcast: 3 episodes)")
    return {
        "media_dir": media_dir,
        "book_file1": book_file1,
        "book_file2": book_file2,
        "pod_files": pod_files,
    }


def docker_base_cmd():
    cmd = ["docker"]
    ctx = os.environ.get("OL_DOCKER_CONTEXT")
    if ctx:
        cmd.extend(["--context", ctx])
    return cmd


def http_call(url, method="GET", data=None, headers=None, timeout=15):
    hdrs = dict(headers or {})
    body = None
    if data is not None:
        body = json.dumps(data).encode("utf-8")
        if "Content-Type" not in hdrs:
            hdrs["Content-Type"] = "application/json"

    req = urllib.request.Request(url, data=body, headers=hdrs, method=method)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            raw = resp.read()
            text = raw.decode("utf-8", errors="replace") if raw else ""
            try:
                parsed = json.loads(text) if text else {}
            except json.JSONDecodeError:
                parsed = text  # some endpoints answer plain text (e.g. /init -> "OK")
            return resp.status, parsed
    except urllib.error.HTTPError as e:
        raw = e.read()
        try:
            parsed = json.loads(raw.decode("utf-8"))
        except Exception:
            parsed = raw.decode("utf-8", errors="replace")
        return e.code, parsed


def wait_for_server(base_url, max_wait_sec=45):
    deadline = time.time() + max_wait_sec
    while time.time() < deadline:
        try:
            status_code, body = http_call(f"{base_url}/status")
            if status_code == 200 and isinstance(body, dict):
                log("Server is ready and responding to /status")
                return body
        except Exception:
            pass
        time.sleep(1)
    raise TimeoutError(f"Audiobookshelf server did not become ready within {max_wait_sec}s")


def run_abs_cli(bin_path, server_url, token, subcmd, *args, max_bytes=None, timeout_ms=5000):
    cmd = [bin_path, "--server", server_url, "--token", token, "--timeout", str(timeout_ms)]
    if max_bytes is not None:
        cmd.extend(["--max-bytes", str(max_bytes)])
    cmd.append(subcmd)
    cmd.extend(args)

    res = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    out_lines = {}
    for line in res.stdout.splitlines():
        line = line.strip()
        if "=" in line:
            k, v = line.split("=", 1)
            out_lines[k] = v
    return res.returncode, out_lines, res.stdout, res.stderr


def main():
    parser = argparse.ArgumentParser(description="Audiobookshelf integration test runner")
    parser.add_argument("--bin", default="build/host/openlunii_abs_it", help="Path to openlunii_abs_it")
    parser.add_argument("--image", default=PINNED_IMAGE, help="Docker image for Audiobookshelf")
    parser.add_argument("--keep-temp", action="store_true", help="Keep temporary directory")
    args = parser.parse_args()

    bin_path = os.path.abspath(args.bin)
    if not os.path.isfile(bin_path) or not os.access(bin_path, os.X_OK):
        print(f"Error: Executable not found or not executable: {bin_path}", file=sys.stderr)
        print("Build with: make host", file=sys.stderr)
        sys.exit(2)

    check_tool("docker")
    check_tool("ffmpeg")

    temp_dir = tempfile.mkdtemp(prefix="openlunii-abs-it-")
    container_name = f"openlunii-abs-test-{os.getpid()}-{int(time.time())}"
    host_port = find_free_port()
    base_url = f"http://127.0.0.1:{host_port}"

    passed_checks = []
    failed_checks = []

    def check(desc, condition, err_msg=""):
        if condition:
            log(f"PASS: {desc}")
            passed_checks.append(desc)
        else:
            log(f"FAIL: {desc} - {err_msg}")
            failed_checks.append(f"{desc}: {err_msg}")

    try:
        log(f"Temporary directory: {temp_dir}")
        media_info = generate_media(temp_dir)

        config_dir = os.path.join(temp_dir, "config")
        meta_dir = os.path.join(temp_dir, "metadata")
        os.makedirs(config_dir, exist_ok=True)
        os.makedirs(meta_dir, exist_ok=True)

        docker_base = docker_base_cmd()
        docker_run_cmd = docker_base + [
            "run", "-d",
            "--name", container_name,
            "-p", f"127.0.0.1:{host_port}:80",
            "-v", f"{media_info['media_dir']}:/media:ro",
            "-v", f"{config_dir}:/config",
            "-v", f"{meta_dir}:/metadata",
            args.image,
        ]
        log(f"Starting Docker container on port {host_port}...")
        subprocess.run(docker_run_cmd, check=True)

        # Wait for server
        status_body = wait_for_server(base_url)
        check("Initial status not initialized", status_body.get("isInit") is False)

        # Init server root account
        st, init_resp = http_call(
            f"{base_url}/init",
            method="POST",
            data={"newRoot": {"username": "admin", "password": "TestPassword123"}},
        )
        check("Server init succeeded", st in (200, 204))

        # Login
        st, login_resp = http_call(
            f"{base_url}/login",
            method="POST",
            data={"username": "admin", "password": "TestPassword123"},
            headers={"x-return-tokens": "true"},
        )
        check("Login succeeded", st == 200 and "user" in login_resp)
        user_info = login_resp.get("user", {})
        user_id = user_info.get("id")
        jwt_token = user_info.get("accessToken")

        auth_headers = {
            "Authorization": f"Bearer {jwt_token}",
            "Content-Type": "application/json",
        }

        # Create book library
        st, lib_book_resp = http_call(
            f"{base_url}/api/libraries",
            method="POST",
            data={
                "name": "Audiobooks",
                "mediaType": "book",
                "folders": [{"fullPath": "/media/books"}],
            },
            headers=auth_headers,
        )
        book_lib_id = lib_book_resp.get("id") or lib_book_resp.get("library", {}).get("id")
        check("Created book library", st in (200, 201) and bool(book_lib_id))

        # Create podcast library
        st, lib_pod_resp = http_call(
            f"{base_url}/api/libraries",
            method="POST",
            data={
                "name": "Podcasts",
                "mediaType": "podcast",
                "folders": [{"fullPath": "/media/podcasts"}],
            },
            headers=auth_headers,
        )
        podcast_lib_id = lib_pod_resp.get("id") or lib_pod_resp.get("library", {}).get("id")
        check("Created podcast library", st in (200, 201) and bool(podcast_lib_id))

        # Trigger scans and poll until items are discovered
        http_call(f"{base_url}/api/libraries/{book_lib_id}/scan", method="POST", headers=auth_headers)
        http_call(f"{base_url}/api/libraries/{podcast_lib_id}/scan", method="POST", headers=auth_headers)

        log("Waiting for scan to index items...")
        book_items = []
        podcast_items = []
        deadline = time.time() + 35
        while time.time() < deadline:
            _, b_resp = http_call(f"{base_url}/api/libraries/{book_lib_id}/items", headers=auth_headers)
            _, p_resp = http_call(f"{base_url}/api/libraries/{podcast_lib_id}/items", headers=auth_headers)
            b_results = b_resp.get("results", []) if isinstance(b_resp, dict) else []
            p_results = p_resp.get("results", []) if isinstance(p_resp, dict) else []
            if len(b_results) >= 1 and len(p_results) >= 1:
                book_items = b_results
                podcast_items = p_results
                break
            time.sleep(1)

        check("Scan completed with book and podcast items", len(book_items) >= 1 and len(podcast_items) >= 1)

        # The podcast item can appear before its episodes are final: wait until the
        # expanded item reports 3 episodes with the same ids on two consecutive polls.
        stable_ids, previous = None, None
        deadline = time.time() + 30
        while podcast_items and time.time() < deadline:
            _, detail = http_call(f"{base_url}/api/items/{podcast_items[0]['id']}?expanded=1",
                                  headers=auth_headers)
            episodes = detail.get("media", {}).get("episodes", []) if isinstance(detail, dict) else []
            ids = sorted(e.get("id") for e in episodes)
            if len(ids) == 3 and ids == previous:
                stable_ids = ids
                break
            previous = ids
            time.sleep(1)
        check("Podcast episodes are stable after scan", stable_ids is not None, f"last={previous}")

        # Create API keys: one long-lived, one expiring in 5 seconds
        st, key_long_resp = http_call(
            f"{base_url}/api/api-keys",
            method="POST",
            data={"name": "cli-long", "expiresIn": 3600, "isActive": True, "userId": user_id},
            headers=auth_headers,
        )
        long_api_key = key_long_resp.get("apiKey", {}).get("apiKey")
        check("Created long-lived API key", st in (200, 201) and bool(long_api_key))

        st, key_short_resp = http_call(
            f"{base_url}/api/api-keys",
            method="POST",
            data={"name": "cli-short", "expiresIn": 5, "isActive": True, "userId": user_id},
            headers=auth_headers,
        )
        short_api_key = key_short_resp.get("apiKey", {}).get("apiKey")
        check("Created 5s expiring API key", st in (200, 201) and bool(short_api_key))

        # --- Test 1: Authentication OK ---
        rc, out, _, _ = run_abs_cli(bin_path, base_url, long_api_key, "libraries")
        check("Authentication OK with valid API key", rc == 0 and out.get("STATUS") == "OK" and out.get("HTTP_STATUS") == "200")

        # --- Test 2: Wrong key -> auth error ---
        rc, out, _, _ = run_abs_cli(bin_path, base_url, "invalid_bad_key_12345", "libraries")
        check("Wrong key yields auth error status", rc != 0 and out.get("STATUS") == "AUTH_ERROR" and out.get("HTTP_STATUS") == "401")

        # --- Test 3: Expired key (after waiting) -> auth error ---
        log("Sleeping 6s for short-lived key expiration...")
        time.sleep(6)
        rc, out, _, _ = run_abs_cli(bin_path, base_url, short_api_key, "libraries")
        check("Expired key yields auth error status", rc != 0 and out.get("STATUS") == "AUTH_ERROR" and out.get("HTTP_STATUS") == "401")

        # --- Test 4: Catalogue lists both libraries with correct mediaType ---
        rc, out, _, _ = run_abs_cli(bin_path, base_url, long_api_key, "libraries")
        types = [out.get("LIB_0_TYPE"), out.get("LIB_1_TYPE")]
        check("Catalogue lists both libraries with correct mediaType", rc == 0 and "book" in types and "podcast" in types)

        # Retrieve items from book library and podcast library
        rc, out_books, _, _ = run_abs_cli(bin_path, base_url, long_api_key, "items", book_lib_id)
        book_id = out_books.get("ITEM_0_ID")
        check("Items retrieved from book library", rc == 0 and bool(book_id))

        rc, out_pods, _, _ = run_abs_cli(bin_path, base_url, long_api_key, "items", podcast_lib_id)
        podcast_id = out_pods.get("ITEM_0_ID")
        check("Items retrieved from podcast library", rc == 0 and bool(podcast_id))

        # --- Test 5: Book detail = 2 audio files + chapter marks ---
        rc, out_book_detail, _, _ = run_abs_cli(bin_path, base_url, long_api_key, "item", book_id)
        files_cnt = int(out_book_detail.get("FILES_COUNT", "0"))
        chap_cnt = int(out_book_detail.get("CHAPTERS_COUNT", "0"))
        check("Book detail has 2 audio files and chapter marks", rc == 0 and files_cnt >= 2 and chap_cnt >= 2, f"files={files_cnt}, chapters={chap_cnt}")
        file0_ino = out_book_detail.get("FILE_0_INO")
        file1_ino = out_book_detail.get("FILE_1_INO")

        # --- Test 6: Podcast = 3 episodes with ids ---
        rc, out_pod_detail, _, _ = run_abs_cli(bin_path, base_url, long_api_key, "item", podcast_id)
        ep_cnt = int(out_pod_detail.get("EPISODES_COUNT", "0"))
        ep0_id = out_pod_detail.get("EPISODE_0_ID")
        ep1_id = out_pod_detail.get("EPISODE_1_ID")
        ep2_id = out_pod_detail.get("EPISODE_2_ID")
        check(
            "Podcast has 3 episodes with IDs",
            rc == 0 and ep_cnt == 3 and bool(ep0_id) and bool(ep1_id) and bool(ep2_id),
            f"episodes={ep_cnt}, ep0={ep0_id}, ep1={ep1_id}, ep2={ep2_id}",
        )

        # --- Test 7: Full download byte-identical to source file ---
        dl_target = os.path.join(temp_dir, "downloaded_01.mp3")
        rc, out_dl, _, _ = run_abs_cli(bin_path, base_url, long_api_key, "download", book_id, file0_ino, dl_target)
        src1_hash = file_sha256(media_info["book_file1"])
        dst1_hash = file_sha256(dl_target) if os.path.exists(dl_target) else ""
        check(
            "Full download is byte-identical to source file",
            rc == 0 and src1_hash == dst1_hash,
            f"src_hash={src1_hash}, dst_hash={dst1_hash}",
        )

        # --- Test 8: Interrupted download then resume -> byte-identical ---
        resume_target = os.path.join(temp_dir, "resumed_02.mp3")
        src2_hash = file_sha256(media_info["book_file2"])
        src2_size = os.path.getsize(media_info["book_file2"])

        # First pass: limit to 500 bytes to simulate interruption
        rc1, out_part, _, _ = run_abs_cli(
            bin_path, base_url, long_api_key, "download", book_id, file1_ino, resume_target, max_bytes=500
        )
        part_size = os.path.getsize(resume_target) if os.path.exists(resume_target) else 0
        check(
            "Download interrupted after 500 bytes",
            part_size == 500 and out_part.get("INTERRUPTED") == "1",
            f"size={part_size}, interrupted={out_part.get('INTERRUPTED')}",
        )

        # Second pass: resume to completion
        rc2, out_res, _, _ = run_abs_cli(
            bin_path, base_url, long_api_key, "download", book_id, file1_ino, resume_target
        )
        dst2_hash = file_sha256(resume_target) if os.path.exists(resume_target) else ""
        check(
            "Resumed download is byte-identical to source file",
            rc2 == 0 and src2_hash == dst2_hash and os.path.getsize(resume_target) == src2_size,
            f"src_hash={src2_hash}, dst_hash={dst2_hash}",
        )

        # --- Test 9: Progress PUT then GET round trip for book and one episode ---
        # Book progress
        rc_pb, _, _, _ = run_abs_cli(
            bin_path, base_url, long_api_key, "progress-put", book_id, "12000", "40000", "300000", "0"
        )
        rc_gb, out_gb, _, _ = run_abs_cli(bin_path, base_url, long_api_key, "progress-get", book_id)
        check(
            "Progress round trip for book",
            rc_pb == 0 and rc_gb == 0 and out_gb.get("CURRENT_MS") == "12000" and out_gb.get("FINISHED") == "0",
            f"current={out_gb.get('CURRENT_MS')}, fin={out_gb.get('FINISHED')}",
        )

        # Podcast episode progress
        rc_pp, out_pp, err_pp, _ = run_abs_cli(
            bin_path, base_url, long_api_key, "progress-put", podcast_id, ep0_id, "1800", "2000", "900000", "1"
        )
        rc_gp, out_gp, _, _ = run_abs_cli(bin_path, base_url, long_api_key, "progress-get", podcast_id, ep0_id)
        check(
            "Progress round trip for podcast episode",
            rc_pp == 0 and rc_gp == 0 and out_gp.get("CURRENT_MS") == "1800" and out_gp.get("FINISHED") == "1",
            f"current={out_gp.get('CURRENT_MS')}, fin={out_gp.get('FINISHED')}",
        )

        # Durations are realistic (the test book is 2 x 20 s = 40 s): Audiobookshelf marks an
        # item finished by itself when little time remains, which would mask the positions.
        # --- Test 10: Offline queue replay after docker pause / unpause ---
        queue_dir = os.path.join(temp_dir, "sync_queue")
        os.makedirs(queue_dir, exist_ok=True)
        # Enqueue offline progress update
        rc_eq, out_eq, _, _ = run_abs_cli(
            bin_path, base_url, long_api_key, "queue-enqueue", queue_dir, book_id, "16000", "40000", "400000", "0",
            str(int(time.time() * 1000)),  # anchor = current server-comparable time (ms since epoch)
        )
        check("Queue enqueue offline update", rc_eq == 0 and out_eq.get("QUEUE_COUNT") == "1")

        log("Pausing container to simulate server offline...")
        subprocess.run(docker_base + ["pause", container_name], check=True)

        # Attempt replay while container is paused (should fail due to connection/timeout)
        rc_r1, out_r1, _, _ = run_abs_cli(
            bin_path, base_url, long_api_key, "queue-replay", queue_dir, timeout_ms=1000
        )
        check(
            "Replay during pause fails and retains entry",
            rc_r1 != 0 and out_r1.get("REMAINING_COUNT") == "1",
            f"status={out_r1.get('STATUS')}, remaining={out_r1.get('REMAINING_COUNT')}",
        )

        log("Unpausing container...")
        subprocess.run(docker_base + ["unpause", container_name], check=True)
        time.sleep(1)

        # Replay after unpause (should succeed and drain queue)
        rc_r2, out_r2, _, _ = run_abs_cli(bin_path, base_url, long_api_key, "queue-replay", queue_dir)
        check(
            "Replay after unpause succeeds and clears queue",
            rc_r2 == 0 and out_r2.get("REMAINING_COUNT") == "0",
            f"status={out_r2.get('STATUS')}, remaining={out_r2.get('REMAINING_COUNT')}",
        )

        # Verify updated progress on server
        rc_v, out_v, _, _ = run_abs_cli(bin_path, base_url, long_api_key, "progress-get", book_id)
        check("Server reflected replayed queue progress", rc_v == 0 and out_v.get("CURRENT_MS") == "16000",
              f"current={out_v.get('CURRENT_MS')}")

        # --- Test 11: Connection refused -> network error status ---
        unused_port = find_free_port()
        rc_cr, out_cr, _, _ = run_abs_cli(
            bin_path, f"http://127.0.0.1:{unused_port}", long_api_key, "libraries", timeout_ms=1000
        )
        check(
            "Connection refused returns network error status",
            rc_cr != 0 and (out_cr.get("STATUS") == "NET_ERROR" or out_cr.get("CODE") == "-9"),
            f"status={out_cr.get('STATUS')}, code={out_cr.get('CODE')}",
        )

    finally:
        # Clean up container
        log(f"Stopping and removing container {container_name}...")
        try:
            subprocess.run(
                docker_base + ["rm", "-f", container_name],
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                check=False,
            )
        except Exception as e:
            log(f"Warning during container cleanup: {e}")

        # Clean up temp dir
        if not args.keep_temp:
            shutil.rmtree(temp_dir, ignore_errors=True)
        else:
            log(f"Kept temp directory: {temp_dir}")

    # Summary
    log("=" * 60)
    log(f"Integration Test Summary: {len(passed_checks)} PASSED, {len(failed_checks)} FAILED")
    for p in passed_checks:
        log(f"  [OK] {p}")
    for f in failed_checks:
        log(f"  [FAIL] {f}")
    log("=" * 60)

    if failed_checks:
        sys.exit(1)
    log("All integration tests passed successfully.")
    sys.exit(0)


if __name__ == "__main__":
    main()
