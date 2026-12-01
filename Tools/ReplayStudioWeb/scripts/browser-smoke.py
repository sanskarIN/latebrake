#!/usr/bin/env python3
"""Offline browser smoke test using an injected local bundle and a disposable v2 fixture.

No local server or remote site is used. The production page retains its strict CSP;
only this isolated test document removes the CSP before inserting compiled sources.
Requires Python Playwright and a local Chromium executable for optional smoke QA.
"""
from __future__ import annotations
import argparse
import os
from pathlib import Path
import re
import shutil
import subprocess
import sys
import tempfile
from contextlib import suppress

ROOT = Path(__file__).resolve().parent.parent


def browser_executable() -> str:
    candidates = (os.environ.get("CHROMIUM_PATH"), shutil.which("chromium"),
                  shutil.which("chromium-browser"), shutil.which("google-chrome"))
    for candidate in candidates:
        if candidate and Path(candidate).is_file():
            return candidate
    raise RuntimeError("No local Chromium executable found; set CHROMIUM_PATH")


def make_fixture(directory: Path) -> Path:
    source = directory / "offline-review-test.lbrs"
    subprocess.run(["node", "scripts/create-ci-fixture.mjs", str(source)],
                   cwd=ROOT, check=True, capture_output=True)
    return source


def test_page(fixture: Path, chromium: str) -> int:
    from playwright.sync_api import sync_playwright
    template = (ROOT / "public/index.html").read_text(encoding="utf8")
    template = re.sub(r'<meta http-equiv="Content-Security-Policy"[^>]*>',
                      "", template)
    template = re.sub(r'<script type="module"[^>]*></script>', "", template)
    template = re.sub(r'<link rel="stylesheet"[^>]*>', "", template)
    css = (ROOT / "public/styles.css").read_text(encoding="utf8")
    js = (ROOT / "dist/smoke-app.js").read_text(encoding="utf8")
    checks = 0
    with sync_playwright() as instance:
        browser = instance.chromium.launch(headless=True,
                                           executable_path=chromium,
                                           args=["--no-sandbox"])
        context = browser.new_context(viewport={"width": 1280, "height": 900},
                                      accept_downloads=True)
        page = context.new_page()
        errors: list[str] = []
        remote_requests: list[str] = []
        page.on("pageerror", lambda error: errors.append(str(error)))
        def block_network(route):
            remote_requests.append(route.request.url)
            route.abort()
        page.route("**/*", block_network)
        page.set_content(template)
        page.add_style_tag(content=css)
        page.add_script_tag(content=js)
        page.evaluate("document.dispatchEvent(new Event('DOMContentLoaded'))")
        page.wait_for_timeout(120)
        assert page.locator("#welcome").is_visible(), "Initial import page missing"
        assert not page.locator("#review").is_visible(), "Review visible before import"
        checks += 2
        page.locator("#primaryFile").set_input_files(str(fixture))
        page.wait_for_function("!document.querySelector('#review').classList.contains('hidden')")
        assert "80" in page.locator("#sessionSummary").inner_text()
        assert page.locator("#mapCanvas").is_visible()
        assert page.locator("#chartCanvas").is_visible()
        checks += 3
        page.locator("#playPause").click()
        page.wait_for_timeout(150)
        assert page.locator("#playPause").is_enabled()
        page.locator("#playPause").click()
        checks += 1
        # Human-authored notes must never be promoted to score or race authority.
        page.locator("#noteText").fill("Check native Windows capture identity")
        page.locator("#noteForm button[type=submit]").click()
        assert "1" in page.locator("#noteCount").inner_text()
        checks += 1
        # All review candidates are navigable by mouse/keyboard and optional filters.
        page.locator("#triageLevel").select_option("review")
        assert page.locator("#triageList").is_visible()
        page.locator("#triageLevel").select_option("all")
        assert page.locator("#triageSummary").inner_text()
        checks += 2
        # Local exports require an explicit consent interaction and create no requests.
        page.locator("#exportButton").click()
        page.locator("#exportConsent").check()
        with page.expect_download(timeout=10000) as download_info:
            page.locator("#confirmExport").click()
        result = download_info.value
        assert result.suggested_filename.endswith(".json"), result.suggested_filename
        assert result.failure() is None
        checks += 2
        # Mobile layout and keyboard navigation should not throw runtime errors.
        page.set_viewport_size({"width": 390, "height": 844})
        page.wait_for_timeout(150)
        assert page.locator("#mapCanvas").is_visible()
        page.keyboard.press("Tab")
        assert page.evaluate("document.activeElement !== null")
        checks += 2
        assert not errors, f"Browser runtime errors: {errors[:5]}"
        assert not remote_requests, f"Disallowed remote requests: {remote_requests[:5]}"
        checks += 2
        context.close()
        browser.close()
    return checks


def main() -> int:
    parser = argparse.ArgumentParser(description="Offline Chromium Replay Studio source smoke")
    parser.add_argument("--fixture", type=Path, help="Existing v2 archive; otherwise generate")
    args = parser.parse_args()
    try:
        subprocess.run(["node", "scripts/browser-smoke-bundle.mjs"],
                       cwd=ROOT, check=True, capture_output=True)
        executable = browser_executable()
        if args.fixture:
            checks = test_page(args.fixture.resolve(), executable)
        else:
            with tempfile.TemporaryDirectory(prefix="latebrake-browser-") as temporary:
                checks = test_page(make_fixture(Path(temporary)), executable)
    except ImportError:
        print("Playwright Python unavailable; install optional playwright dependency", file=sys.stderr)
        return 2
    except (RuntimeError, subprocess.CalledProcessError, AssertionError) as failure:
        print(f"Browser smoke failed: {failure}", file=sys.stderr)
        return 1
    print(f"PASS {checks} offline Chromium smoke assertions (zero remote requests)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
