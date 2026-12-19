# Maintaining the API reference

The maintained [guide](../index.md) links to the sketches compiled in CI. Keep behavioral limits synchronized with [Nostr.h](../../src/Nostr.h). Run `doxygen Doxyfile` from the repository root to regenerate the public header reference under `docs/html` and `docs/xml_output`. The Doxygen build includes optional NIP-04 declarations. These generated directories are ignored by Git.

## GitHub Pages

The `gh-pages/` directory contains the rendered site, styles, search index, Markdown mirrors, `llms.txt` and `llms-full.txt`. Edit the root README, user guides directly under `docs/`, example sketches or the public header. Keep test procedures and measurement files under `docs/maintainers/`. These files stay in the public source repository.

When adding a user guide, update the page list in `tools/pages.py` and the `export.include` list in `library.json`. The latter controls the PlatformIO package and the guides included by `tools/package.py` in the Arduino ZIP. The site check compares these lists and checks search targets. Move obsolete generated pages and assets out of `gh-pages/` when retiring a guide. Deployment uploads the entire directory.

The HTML shell and interactive profile diagram live in `tools/pages`. Site CSS, JavaScript and the icon live in `gh-pages/assets`.

Run these commands from a checkout with Python 3.12.

```sh
python3 -m venv .local/pages-env
.local/pages-env/bin/python -m pip install -r tools/pages/requirements.txt
.local/pages-env/bin/python tools/pages.py
.local/pages-env/bin/python tools/pages.py --check
python3 -m http.server 18755 --bind 127.0.0.1 --directory gh-pages
```

Visit [the local preview](http://127.0.0.1:18755/). The builder creates the ignored `gh-pages/downloads/` directory with an installable Arduino ZIP, individual sketches and standalone PlatformIO ZIPs. It checks links and rejects stale generated documentation in `--check` mode. Commit updated HTML, Markdown and text files alongside source changes. Keep all Wi-Fi settings and test keys blank in distributed examples.

The [Pages workflow](../../.github/workflows/pages.yml) runs on pushes to `main`. To redeploy manually, use **Actions → Arduino Nostr Pages → Run workflow**. Under **Settings → Pages** select **GitHub Actions** as the publishing source. The build generates the downloads and checks the committed documentation before the [deployment job](https://docs.github.com/en/pages/getting-started-with-github-pages/using-custom-workflows-with-github-pages) publishes `gh-pages/`. The [LLM index](https://llmstxt.org/) assumes the project base URL `https://lnbits.github.io/arduino-nostr/`. Update the base and repository URLs in the builder and project ZIP README for a fork or custom domain.

The site contains material intended for public distribution. Generated artifacts omit the private lab directory, credentials, board firmware, local session logs and third-party test packages.
