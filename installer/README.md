# LEGO Island guided installer

A web-based re-creation of the original 1997 LEGO Island setup wizard that walks
players through installing `isle-portable` on every supported platform. It is a
single static page (`index.html`) plus the assets in `assets/`, and is deployed
to GitHub Pages from `master` by `.github/workflows/pages.yml` (the workflow
enables Pages on first run; the site is served from the repository's Pages URL
with all asset paths relative, so it works under any sub-path).

You can see the deployed version on GitHub Pages:
https://isledecomp.github.io/isle-portable/

## Using the guide

The Welcome text, including both occurrences of “the LEGO Island”, matches
the English 1.0 installer. The platform picker adapts its directory prompt.
The Ready and Completed dialogs retain the original headings and instructions
where applicable. Keep that wording when updating the platform steps.

On Windows, macOS, Linux and Nintendo 3DS, following a download link selects
the matching instructions. The Build list also works for an existing download.
Back and Next keep the selection. Start Over or a change of platform resets it.
Use **Copy** to copy a path or command. If clipboard access is unavailable,
the guide selects the text for manual copying.

The percentage counts required steps the player has advanced past. It starts
at zero and stays at 100% through any optional steps. Finish skips the remaining
optional steps. Next continues through them.

## Assets

* `background.png`, `welcome.png`, `select.png`, `ready.png`, `complete.png` are
  the bitmaps embedded in the original installer (`INSTALL.EXE`, a Wise
  Installation System package on the LEGO Island 1.0 CD-ROM). They were
  inflated from the Wise overlay and converted losslessly to indexed PNG.
* `98.css` comes from [98.css](https://github.com/jdan/98.css) (MIT, see
  `LICENSE.98.css`) and provides the Windows 9x widget styling and the
  pixel-accurate MS Sans Serif. The two woff2 fonts are embedded in it as data
  URIs (our only change to the file) so the page also works when opened
  straight from disk via `file://`, where Chrome refuses to load fonts.
* `favicon.png`, `favicon.svg` and `apple-touch-icon.png` are the same icons
  isle.pizza uses.
* `selfcheck.js` holds the test hooks below; it is only loaded when one of the
  test URL parameters is present, so visitors never download it.

## Working on it

Open the folder with any static file server, for example:

```sh
python3 -m http.server -d installer 8000
```

Useful URL parameters while editing:

* `#windows`, `#switch`, ... preselects a platform, so a platform-specific link
  can be shared. The wizard never writes to the URL itself.
* `?page=welcome|select|ready|install|complete&step=N` jumps to a page.
  Steps are zero-based. For example, `?page=install&step=5#xbox` opens the
  Xbox settings path. Check it in portrait WebKit when changing line wrapping.
* `?help=1` opens the help box, `?exit=1` the exit confirmation.
* `?vw=412&vh=915&dpr=2.625` pretends the viewport has that size and pixel
  density (headless Chrome cannot go below 500px wide), which is how the
  portrait phone layout is tested.
* `?keytest=1` exercises keyboard navigation, focus recovery, build selection
  and Finish. It prevents the test download. `?dragtest=1` tests window dragging.
  Both print their results in a `<pre>`.
* `?check=1` renders every platform and build in both layouts. Inspect
  `<pre id="check">` for overflow, clipping, short last lines or unexpected
  progress values. `SCROLL` is expected for the taller phone list.

The 640×480 scene favors whole device pixels for crisp text and scales
continuously near the next whole size. Narrow screens use a single column
(`#stage.portrait`). Text areas must not use `overflow` clipping.
Under a fractional `zoom` Chrome rounds the clip
edge and the first glyph column differently and cuts the column off. Any box
that does clip must keep 2px between its edge and its text; `?check=1`
reports violations as `CLIPRISK`. Drag a window by its title bar. The platform
list takes focus when it opens. Arrow keys and typing a letter select an item.
Use Alt with an underlined letter for button shortcuts while the list is
focused. Esc cancels, Enter activates the focused control and F1 opens Help.

Platform instructions live in `PLATFORMS` in `index.html`. A step can be an
object or a function of the selected build. Use `path` for a copyable path,
`detail` for other subtitles and `command()` for copyable shell commands.
Keep optional steps at the end. Download links target the `continuous` release.
