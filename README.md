# Gorilla Presenter

Gorilla Presenter is a Qt/C++ slide player for short talks, lab reports and live
demos. Write slides in a text editor using JSON and HTML, keep them alongside
your code in Git, or generate them from a script. A separate projector window
shows the slides while you control the presentation.

## Your first presentation

1. Start Gorilla Presenter without arguments. The **Controller** is for you.
   The **Projector** shows what the audience sees. Use the arrows to try the
   four-slide [rehearsal](src/demos/hello.json).
2. Choose **New…** in the controller, select a starter or corporate template,
   and save the resulting presentation. The built-in [two-slide starter](src/demos/starter.json)
   and [corporate template](src/demos/corporate.json) can also be copied directly.
   The new deck becomes active. Use **Open…** for an existing presentation.
3. Click **⋮** in its row and choose **Edit slide…**. Replace the title and
   name. Choose **Save as…** and add the saved copy to the list when prompted.
   The audience still sees the previous deck.
4. Tick **Current** beside the new copy. Use the right arrow for the second
   slide. The counter shows the current slide and total.
5. Choose **Output screen** if you have a second display, then **Full screen**.
   In the projector, press **.** to pause or resume and **Esc** to leave full
   screen. **Presenter view** keeps notes and previews on your own display
   when you use an extended desktop.

Open **⚙ Settings** to configure transitions, camera devices and the break
design. You can keep this window open while using the controller. The
pause button and presentation/camera switch stay in the bottom bar.
The same settings window contains the language selector (system language,
English or German); restart Gorilla Presenter after changing it.

The presentation list is stored in the application settings and restored on
the next start. Presentations supplied on the command line take precedence;
the built-in demo is not added to the stored list.

On Linux, `make install` also installs a desktop launcher and associates files
ending in `.gorilla.json` with Gorilla Presenter. The install prefix defaults
to `/usr/local`; choose another one with `qmake PREFIX=/path/to/prefix`.
For a Debian package, run `packaging/build-deb.sh --libqtr3d /path/to/libqtr3d`;
the resulting package is written to `packaging/` and includes the launcher,
MIME association and icon.

## Create a two-slide talk in JSON

Save this as `talk.json` in UTF-8.

```json
{
  "settings": {
    "size": "1280x720",
    "background": "#ffffff",
    "clearcolor": "#ffffff",
    "html-scale": "3",
    "htmlstyle": "h1 { color: #175580; }"
  },
  "slides": [
    { "html": "<h1>How fast is our search?</h1><p>A lab demo</p>",
      "notes": "Ask the audience to predict the result." },
    {
      "background": "#e5f5ed",
      "html": "<h1>Experiment</h1><ol><li>Double the input size.</li><li>Count the comparisons.</li></ol>"
    }
  ]
}
```

From the directory containing the executable and your file, run

```sh
./gorilla-presenter talk.json
```

The first valid deck opens on slide one. With no presentation file, the
built-in [demo](src/demos/hello.json) starts instead. Use **Open…** to add
another JSON deck and switch to it. Each deck remembers its slide during
the session. Choose **Output screen** when multiple displays are available,
then focus the projector and press **F11** for full screen.

## What you can present

- **Text and images.** Use inline HTML or point `html` to a file such as
  [hello_slide.html](src/demos/hello_slide.html). Qt's `QTextDocument` supports
  a subset of HTML and CSS. You can include lists, tables and images.
- **Shared styles.** Set the canvas `size` once. Each slide can override
  `htmlstyle`, `html-scale`, `background` and `clearcolor`. The background
  fills the slide with a colour or a stretched JPG or PNG image. The clear
  colour shows around the slide during transitions.
- **Master slides.** Define reusable layouts in a top-level `masters` object
  and reference one from a slide with `"master": "name"`. Slide fields override
  inherited master fields, so a master can provide fonts, colours, logos,
  headers and footers without preventing local adjustments.
- **Slide numbers.** Set `"slide-numbering": true` in `settings` to show an
  unobtrusive `current / total` number. Use `slide-number-format` to customize
  it, for example `"Folie %1 von %2"`.
- **Headers and footers.** Set optional `header` and `footer` strings in
  `settings`; individual slides may override either value.
- **Portable resources.** Keep files beside the presentation or embed them in
  the top-level `resources` array. Each entry has a `name` and `content`.
  Use plain text for HTML and Base64 for images. Embedded names take priority.
  External files are searched in the working directory before the deck directory.
- **Video and cameras.** Set a slide's `background` to `stream://demo.mp4` for
  a local video or `stream://:0` for the first camera. OpenCV supplies the
  frames. Stream slides bypass HTML rendering and have no audio playback.
- **Animated logos.** Design a [break screen](#break-screen) in the controller
  or select a saved animation with `--logo=logos.json`.
- **Multiple talks.** Pass several JSON files in order. The controller lists
  each file, its current slide and its slide count. Select the active talk
  or edit its slide number to jump directly to a slide.

## Authoring and sharing

Use `markdown` for inline Markdown or the name of a UTF-8 `.md` file. The
following deck mixes Markdown and HTML. Store `results.md` beside the JSON.

```json
{
  "settings": { "size": "1280x720", "background": "#ffffff", "html-scale": "2" },
  "slides": [
    { "markdown": "# Lab report\n\n- Setup\n- Results" },
    { "markdown": "results.md", "notes": "Discuss the outliers." },
    { "html": "<h1>Questions?</h1>" }
  ]
}
```

Qt renders Markdown. A non-empty `markdown` field takes precedence over `html`.
The existing `reveal` fragments are still HTML.

Under **Presentations**, select **Live reload** to watch the active JSON file
while rehearsing. It starts off. Save the JSON again after changing an external
image or text file. The player keeps the current slide number where possible
and shows the last remaining slide if the deck shrinks. Invalid JSON leaves
the previous deck in place. Reloads wait until a break or camera feed ends.

### AI edit

Right-click a saved presentation and choose **AI edit…**. Select a configured
OpenAI/ChatGPT or Anthropic/Claude provider (the entry indicates whether it
comes from local or system settings), choose the whole presentation or the
current slide, and describe the desired changes. API keys can come from system
settings or local Gorilla-Presenter settings; local keys are stored unencrypted
and are clearly identified as less secure. The generated JSON is validated and shown in a
before/after preview. Nothing is written until **Apply changes** is confirmed,
and the source is rechecked immediately before the atomic save.

Configure providers first under **Settings → AI providers**. The list starts
empty; **Add…** creates an OpenAI/ChatGPT or Anthropic/Claude entry with its
endpoint URL, API key, model and maximum token count. The AI-edit dialog only
shows providers that have been configured there. Use **Test** beside the
provider list to send a minimal request and verify the endpoint and API key
before opening AI Edit.

Choose **New… → AI — create from a description** to generate a new presentation
from a natural-language brief. Gorilla Presenter sends a starter deck as format
context, validates the returned JSON, shows a complete before/after preview and
only writes the selected file after **Create presentation** is confirmed.

### Edit a slide visually

In **Presentations**, click **⋮** or right-click a row and choose **Edit slide…**. The editor
uses that deck's last playback position, or its first slide if it has never
been shown. Editing another deck leaves the projector on the active deck.

The editor opens at the selected playback step. Choose the part to edit
above the text area. The preview uses the projector renderer and shows
the base slide plus all reveals up to the selected step.

- **Base · HTML** edits rich text. Select text to change its font, point
  size, colour, bold, italic or underline. Use the alignment menu for left,
  centre, right or justified paragraphs. Select one or more paragraphs and
  click **Bullets** or **Numbering**. Click the active list button again to
  return those paragraphs to ordinary text.
- **Base · Markdown** edits Markdown source with a rendered preview.
- **Reveal** edits one HTML fragment. **Add reveal** appends a step and
  **Remove reveal** deletes the selected step. Editing a fragment leaves the
  base text untouched.
- **Add image…** embeds a PNG or JPEG. Select an image, set its width as a
  percentage of slide width, then click or drag in the preview to place its
  centre. Images keep their aspect ratio and appear above the text on every
  step of that slide. Parts outside the slide are cropped.
- **Speaker notes** apply to all steps and stay off the projector.

Use **Save as…** to save the full deck under another name. Add the copy
to the list when prompted or use **Open…** later. Keep it beside the original if it uses relative files.
Editing base text stores it inline. Qt may simplify HTML formatting. Unedited
text references and existing embedded resources are preserved. External
files stay unchanged. Stream slides still require a source file editor.

For hand-written JSON, use an `images` array on the slide. The example places
a picture three quarters of the way across the slide, halfway down, at 20%
of the slide width. The `src` can name an embedded resource or a local file.

```json
{
  "settings": { "background": "#ffffff" },
  "slides": [
    {
      "markdown": "# Experiment",
      "images": [{ "src": "setup.png", "x": 0.75, "y": 0.5, "width": 0.2 }]
    }
  ]
}
```

### Export a deck

Use **⋮** or right-click the deck in **Presentations** to export it. Both commands read
the saved JSON from disk and support static slides.
Replace camera and video backgrounds with still images before exporting.

- **Bundle JSON…** embeds external text and images used by the renderer.
  Review the local files before confirming. The resulting JSON keeps speaker
  notes, playback settings and existing resources. Open it directly in Gorilla
  Presenter on another computer.
- **Export PDF…** writes one rasterised page per slide and reveal step at the
  slide's aspect ratio. Speaker notes, animations and timing are omitted.

## Incremental reveals and timed playback

Use `reveal` on an HTML slide to append fragments one at a time. This example
shows a question, adds two hints at five-second intervals, then waits on
the answer for manual navigation.

```json
{
  "settings": { "background": "#ffffff", "advance-ms": 5000 },
  "slides": [
    {
      "html": "<h1>What happens when the input doubles?</h1>",
      "reveal": ["<p>Count the comparisons.</p>", "<p>Assume a linear search.</p>"]
    },
    { "html": "<h1>Twice as many in the worst case.</h1>", "advance-ms": 0 },
    { "html": "<h1>Questions?</h1>" }
  ]
}
```

Each reveal counts as a slide in the navigator. **Previous** hides the last
fragment. All steps inherit the original notes and background. Use static
backgrounds for reveals since streams bypass HTML rendering.

Set `advance-ms` in `settings` or override it on a slide. A positive integer
sets the reading time in milliseconds after the transition finishes. Zero
disables automatic advance. The default is manual playback. A break or live
camera suspends automatic advance. Returning to the presentation starts a
fresh interval. Playback stops at the last slide of the current deck.

## Presenter view

Click **Presenter view** in the controller to open a separate window on your
own screen. Use an extended desktop to keep it private. The window shows the
current and next slides, the slide number and plain-text speaker notes from
the optional `notes` field. Notes stay out of the projected slide.

Use **Previous**, **Next** or click a thumbnail to jump to a slide. Stream and
video slides have placeholders so previews never start another capture.
With OpenCV, press **C** in the presenter window or click **Show camera**
to use the device selected in **Settings → Camera**. Press **C** again or click
**Show presentation** to return to the same slide. Both windows follow
the same source selection.

Click the alarm clock to start the talk timer. It runs across deck changes
and breaks. Use the pause or play icon to pause or resume it, or the circular
arrow to stop it and return to zero.

## Live camera

With OpenCV enabled, set the device number in **Settings → Camera** (starting at
zero) and select **Camera**. The projector keeps the slide visible until
the first frame arrives and uses the selected transition. Change the number
to switch cameras. **Presentation** releases the camera and returns to the
same slide. A video slide restarts when restored. On Linux, the controller
shows the device name beside its number when available from sysfs. Multiple
device numbers can share a name.

Slide and deck navigation are disabled during camera use. If the device
cannot open or stops sending frames, the controller reports the error and
returns to presentation mode. Without OpenCV, both camera controls are
disabled.

## Projector controls

The left and right arrow buttons in the controller and presenter view move
between slides. Hover over an icon to see its action. For keyboard controls,
focus the projector. Use **Projector** to bring the output window back into view.

Choose **Settings → Presentation → Transition** or press **F5**, **F6** or
**F7** in the controller or projector. The projector previews the effect on the current slide.
The transition selector shows the active effect, which also applies to subsequent
slide changes. The initial transition is Cube. The duration field next
under **Transition** sets the length of subsequent effects (default 300 ms,
maximum 10 seconds). Set it to 0 ms for direct cuts.

| Key or gesture | Action |
| --- | --- |
| Right / Page Down | Next slide |
| Left / Page Up | Previous slide |
| Up / Down | Next / previous presentation |
| F5 / F6 / F7 | Cube / rotate / slide transition |
| F11 | Toggle full screen |
| Esc | Leave full screen |
| Mouse wheel | Zoom |
| Period | Pause or resume the presentation view |
| S | Switch between unlit textures and Phong lighting |

## Break screen

1. Open **Settings → Break screen** and select **My default**. Click the **Background** swatch to choose a solid
   colour. **Use slide colour** restores the current slide's clear colour.
   A solid background works on its own, without a logo.
2. Optionally click **+** to add a logo or **−** to remove one. Choose a front PNG or JPEG. Leave the back
   empty for a mirrored copy or choose a second image. With OpenCV you can
   also enter a `stream://` source.
3. Click the eye icon (**Preview**) to see the animation in Settings. Adjust
   position, scale and rotation. Start at `0,0,-5` for a centred logo.
   Positive X moves right and positive Y moves up. More negative Z moves
   the logo farther away. Set all three speeds to zero for a still image.
   Negative speeds reverse rotation. Use the selector to edit multiple logos.
4. Click the pause button in the controller or press the period key in the projector. The controller
   closes the preview and shows the current design on the projector. You can
   reopen **Preview** and edit during a break. Changes reach the audience at
   the next pause. **Resume (.)** returns to the same slide.
   Slide and deck navigation are locked during the break. Media can keep playing.
5. QSettings stores your default automatically. **Save As…** exports a JSON
   snapshot with absolute image paths. Speeds are displayed in degrees per
   second and stored in degrees per 10 ms tick.

The optional top-level `background` field sets the break colour. Older logo
files without this field follow the slide colour. A colour-only file looks
like this.

```json
{
  "background": "#17324a",
  "logos": []
}
```

For a desktop shortcut, use the executable and the desired animation file
with absolute paths. You can also supply a presentation file.

```sh
/opt/gorilla-presenter --logo="/home/me/School logo.json" /home/me/lecture.json
```

With `--logo`, **Command line (read-only)** is selected at startup. Inspect
each logo or switch to **My default** to edit your personal settings. The
command-line file is protected from export and never replaces your default.
Without an argument the controller starts with **My default**.

### Override the break screen for one presentation

Choose a company logo as the front in **My default** or in the selected
`--logo` profile. Save the following deck as `training.json` and place
`training-topic.png` beside it. The first logo now shows the topic on the
back. Its front, position, rotation, scale and background still come from
the selected profile. Leave rotation enabled to see both sides.

```json
{
  "settings": {
    "break-screen": {
      "logos": [{ "back": "training-topic.png" }]
    }
  },
  "slides": [{ "html": "<h1>Training</h1>" }]
}
```

- Each entry in `settings.break-screen.logos` overrides the matching logo by
  position. Use `[{}, {"back": "topic.png"}]` to change only the second logo.
  Omitted fields and additional base logos stay unchanged.
- The supported logo fields are `front`, `back`, `pos`, `spin` and `scale`.
  Set `back` to an empty string to mirror the front. A new logo needs a
  `front`. Set `settings.break-screen.background` to override the break colour.
- Relative media paths in the override start in the presentation directory.
  Keep these files with the JSON, including when using **Bundle JSON…**.
  An unreadable override image leaves the base value in use.
- Preview and pause show the combined result. The break controls and
  **Save As…** still refer to the base profile. Switching to a deck without
  overrides restores the base automatically.

## Build and development status

### Desktop integration (Linux)

The repository includes a desktop entry and a dedicated `*.gorilla.json` MIME
type under `packaging/`. Install them for the current user after building:

```sh
mkdir -p "$HOME/.local/share/applications" "$HOME/.local/share/mime/packages"
install -m 644 packaging/gorilla-presenter.desktop "$HOME/.local/share/applications/"
install -m 644 packaging/application-x-gorilla-presenter.xml "$HOME/.local/share/mime/packages/"
update-mime-database "$HOME/.local/share/mime"
update-desktop-database "$HOME/.local/share/applications"
```

The desktop file expects `gorilla-presenter` on `PATH` and passes selected
presentations as command-line arguments.

Edit presentations in a text editor and load them through **Open…** or the
command line.

The [qmake project](src/gorilla-presenter.pro) includes libqtr3d from source.
Place the two checkouts side by side so that `../libqtr3d/libqtr3d.pro`
exists relative to the repository root. Qt 5.15 and Qt 6 are supported with Widgets,
OpenGL and OpenGL Widgets. qmake enables video and camera support
(`with_opencv`) when it finds `opencv2/videoio.hpp` in the supplied include
paths, `/usr/include/opencv4` or `/usr/local/include/opencv4`. This requires
the OpenCV core and videoio libraries at link time. The compatibility build is
tested with Qt 5.15.13; Qt 6 remains supported through version-conditional code paths.

Use a fresh build
directory when switching configurations. Without OpenCV, stream slides show
their HTML over the clear colour and streamed logo faces are skipped.

From the repository root, with the desired Qt qmake on your path, run

```sh
mkdir -p build
cd build
qmake ../src/gorilla-presenter.pro
make -j2
./gorilla-presenter
```

For a different checkout location, pass `LIBQTR3D_PATH=/absolute/path/to/libqtr3d`
to qmake. For a custom OpenCV installation, also pass `INCLUDEPATH+=/path/to/include/opencv4`
and `QMAKE_LIBDIR+=/path/to/lib` and ensure the runtime loader can find the
shared libraries.

To follow a slide through the code, start with [GoPrPresentation](src/goprpresentation.cc)
for JSON loading and [GoPrPlayer](src/goprplayer.cc) for navigation. The
[standard renderer](src/goprstandardrenderer.cc) turns HTML into an image.
The [viewer](src/gopropenglviewer.cc) uses libqtr3d to display textured
meshes. Transitions and logos animate their geometry states. The library
provides all shaders. See the [roadmap](ROADMAP.md) for remaining work.

## Playback regression tests

The loading, resource and navigation checks run without a display, camera
or OpenCV. From the repository root, run

```sh
mkdir -p build-tests
cd build-tests
qmake ../tests/playback.pro
make -j2
./playback-test
```

## Licence

See [GNU GPL v3](LICENSE).
