# Maintaining the API reference

The maintained [guide](index.md) links to the sketches compiled in CI. Keep behavioral limits synchronized with [Nostr.h](../src/Nostr.h). Run `doxygen Doxyfile` from the repository root to regenerate the public header reference under `docs/html` and `docs/xml_output`. The Doxygen build includes optional NIP-04 declarations. These generated directories are ignored by Git.

## GitHub Pages

The `gh-pages/` directory contains the rendered site, styles, search index, Markdown mirrors, `llms.txt` and `llms-full.txt`. Edit the root README, documents under `docs`, example sketches or public header. The HTML shell and interactive profile diagram live in `tools/pages`. Site CSS, JavaScript and the icon live in `gh-pages/assets`.

Run these commands from a checkout with Python 3.12.

```sh
python3 -m venv .local/pages-env
.local/pages-env/bin/python -m pip install -r tools/pages/requirements.txt
.local/pages-env/bin/python tools/pages.py
.local/pages-env/bin/python tools/pages.py --check
python3 -m http.server 18755 --bind 127.0.0.1 --directory gh-pages
```

Visit [the local preview](http://127.0.0.1:18755/). The builder creates the ignored `gh-pages/downloads/` directory with an installable Arduino ZIP, individual sketches and standalone PlatformIO ZIPs. It checks links and rejects stale generated documentation in `--check` mode. Commit updated HTML, Markdown and text files alongside source changes. Keep all Wi-Fi settings and test keys blank in distributed examples.

The [Pages workflow](https://github.com/lnbits/arduino-nostr/blob/main/.github/workflows/pages.yml) is manual. In the repository’s **Settings → Pages**, select **GitHub Actions** as the publishing source. From **Actions → Arduino Nostr Pages**, select **Run workflow** on the reviewed revision. The [GitHub Pages deployment job](https://docs.github.com/en/pages/getting-started-with-github-pages/using-custom-workflows-with-github-pages) publishes only that directory, including fresh downloads. The [LLM index](https://llmstxt.org/) assumes the project base URL `https://lnbits.github.io/arduino-nostr/`. Update the base and repository URLs in the builder and project ZIP README for a fork or custom domain.

The site contains material intended for public distribution. Generated artifacts omit the private lab directory, credentials, board firmware, local session logs and third-party test packages.
