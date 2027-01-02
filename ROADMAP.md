# Gorilla Presenter roadmap

Milestones group features and their verification checks. Bugs are tracked separately below.

## Milestone 1 — Stabilisation and porting

The goal is to present a complete talk reliably using the libqtr3d API.

### 1. Port rendering to libqtr3d

The viewer uses Qtr3dWidget, textured meshes and geometry states for slides,
streams, transitions and logos. libqtr3d supplies all shaders. The S key toggles
unlit textures and Phong lighting. The presentation format is unchanged.

Temporary rendering checks covered the demo, both directions of all three
transitions, lighting, zoom, full screen, animated logos and stream updates
using synthetic frames and an OpenCV image sequence.

### 2. MVP — present a local deck from start to finish

A student should be able to open a JSON talk, choose a projector, present,
pause and resume on the same slide without editing configuration files.
HTML and images must work without OpenCV.

- [x] Load local JSON decks from the command line.
- [x] Open a deck from the controller. Start with the first requested deck
      and show the demo only when no deck is supplied.
- [x] Show the current slide number and total. Jump directly to a slide by
      editing its number in the presentation stack.
- [x] Add Next and Previous buttons to the controller.
- [x] Keep the transition selector in sync with F5–F7 in both windows.
      Preview Cube, Rotate or Slide without changing the slide number.
- [x] Toggle full screen with F11. Esc only exits full screen.
- [x] Select the output screen from the controller.
- [x] Add a visible Pause/Resume control linked to the period key. Hide the
      slide during breaks and restore it with its previous zoom.
- [x] Detect OpenCV at build time and disable camera controls when unavailable.
- [x] Switch between presentation and live camera, change devices and
      restore the slide after a failed capture or manual switch.
- [x] Replace unfinished toolbar actions with working navigation controls.

The break screen supports multiple logos, persistent personal settings,
read-only command-line overrides and JSON export for desktop shortcuts.
Alpha blending preserves antialiased edges on transparent logos.

### 3. Stabilise loading and playback

- [x] Report unreadable files, invalid JSON, missing resources and unavailable
      streams with enough context to locate the problem.
- [x] Ensure a newly selected presentation starts on its first slide and
      retains its position on subsequent switches.
- [x] Stop capture when switching devices and join the worker before destruction.
      Verify disconnect, rapid switches and shutdown with simulated devices.

### Completion checks

- [x] Add regression tests for loading, resource lookup and navigation.
- [x] Exercise two decks, HTML, images, transitions, pause, resume and shutdown
      without OpenCV. Switch output between two virtual X11 screens.
- [x] Check simulated camera changes and disconnection, an unavailable device
      with OpenCV, and closing during OpenCV image-sequence playback.
- [x] Verify local MJPEG AVI playback with OpenCV. Check the projector
      framebuffer for green, blue and green again across the loop boundary,
      navigate to a red slide and back, then close during playback.
- [ ] Rehearse on a physical projector and camera with a real video file.
      Check device release and shutdown with the target camera driver.

## Milestone 2 — Break screen

- [x] Feature — Overlay presentation-specific break settings on the selected
      profile, inheriting omitted fields such as the company logo front.
      Preserve the stored profile and restore it when switching decks.
- [x] Choose a separate background colour or follow the slide clear colour.
      Persist the selection and export colour-only or animated JSON profiles.
- [x] Preview changes inside the controller. Snapshot the design at the
      start of each pause so editing leaves the projected break unchanged.
- [x] Use icon buttons with tooltips for logo, preview, pause and save actions.

## Milestone 3 — Presenter tools

- [x] Show the current and next slides and plain-text speaker notes in a
      separate window. Use placeholders for streams.
- [x] Add a talk timer and a thumbnail navigator synchronised with playback.
- [x] Switch sources with the presenter button or C, synchronised
      with the controller. Disable the switch without OpenCV.
- [x] Share navigation icons between windows and show timer actions
      as state-dependent icons with tooltips.

## Milestone 4 — Content and playback

- [x] Reveal HTML fragments incrementally with reversible navigation.
- [x] Advance automatically after a configurable reading time per deck or slide.
      Suspend automatic playback during breaks and live camera use.
- [x] Configure transition duration in the controller, including direct cuts.
- [x] Display Linux camera names alongside OpenCV device numbers when available.

## Milestone 5 — Authoring and sharing

- [x] Reload edited JSON decks during rehearsal.
- [x] Render Markdown alongside existing HTML slides.
- [x] Bundle local slide resources in portable JSON.
- [x] Export slides to PDF.
- [x] Edit, bundle or export the right-clicked deck without switching
      the projected presentation.

## Milestone 6 — WYSIWYG editor

- [x] Edit static HTML text and notes with a live projector preview.
- [x] Save an edited copy in the existing JSON format, preserving notes, resources
      and playback settings.

### Editor features

- [x] Edit Markdown content with a rendered preview.
- [x] Edit individual reveal steps without changing the base slide.
- [x] Place images freely on a slide.

### Feature — Standard WYSIWYG formatting toolbar

- [x] Format rich text with bold, italic, underline and text colour.
- [x] Select the font family and size.
- [x] Align paragraphs left, centre, right or justified.
- [x] Create bulleted and numbered lists.

## Milestone 7 — First-time use and controller layout

### Controller and first presentation

- [x] Give the deck list the full controller width. Move transition type,
      duration, camera selection and break design into non-modal Settings.
      Keep navigation, pause, source switching and output selection visible.
- [x] Show slide position and total together, expose full screen and explain
      private presenter controls and unavailable camera or display choices.
- [x] Add a two-slide starter deck and a menu on each row. Offer to add
      an edited copy to the list without switching the projected deck.
- [x] Guide users through navigation, full screen, pause and editing in
      four slides. Put the GUI quick start before the JSON example.

### Usability check

- [ ] Ask first-time users to create and save a two-slide talk, present it,
      pause, resume and exit full screen without coaching. Test with one and
      two screens. Record time, requests for help and unintended output changes.

## Milestone 8 — Presentation management

- [x] Navigate between slides in the editor without losing pending edits.
- [x] Add, duplicate and delete slides, keeping each slide's reveal steps together.
- [x] Reorder slides by drag and drop.
- [x] Save the current deck with Ctrl+S and keep Save As for creating copies.
- [x] Offer Save, Discard and Cancel before losing unsaved changes.
- [x] Choose a slide background colour or image in the editor.
- [x] Edit per-deck break screen overrides visually. Show inherited values
      and allow individual fields to revert to the base profile.
- [x] Persist the presentation list in Settings and restore it on startup;
      command-line presentations take precedence over the saved list.

## Milestone 9 — Design and templates

- [x] Define master slides for shared layouts and styling.
- [x] Create reusable corporate design templates with fonts, colours and logos.
- [x] Configure headers and footers.
- [x] Add automatic slide numbering.

## Milestone 10 — Presentation tools

- [x] Point to slide content with a virtual laser pointer.
- [x] Draw freehand annotations during a presentation.
- [x] Extend the presenter timer with a countdown and time warnings.
- [x] Make the timer label as large as the layout permits, at least as high as
      the neighbouring control buttons.
- [x] Show keyboard shortcuts with F1.
- [x] Save position and size of the controller, projector and presenter windows.
      Restore the saved geometry only when the current screen environment matches
      the one at save time (at least screen count and each screen's resolution).
- [x] Add an `AI edit…` action beside `Edit slides…` for presentations and
      selected/current slides, with preview and diff before changes are applied.
- [x] Create a new presentation from an AI description via the New menu, with
      provider selection, Gorilla JSON validation, preview and explicit save.
- [x] Introduce a provider-independent AI service using the Strategy pattern:
      an abstract provider interface plus separate OpenAI/ChatGPT and
      Anthropic/Claude implementations.
- [x] Allow API keys to come from either system settings or local
      Gorilla-Presenter settings, with an explicit user choice and a warning
      about the weaker security of locally stored keys.
- [x] Provide a provider-settings **Test** action that validates the endpoint
      and API key with a minimal presentation request before AI Edit is used.
- [x] Cover OpenAI/Anthropic response parsing, Gorilla JSON validation and
      local-vs-system provider selection with deterministic localhost tests.
- [x] Validate AI responses against the Gorilla-Presenter deck structure and keep
      generated presentations as drafts until the user confirms them.

## Milestone 11 — Release 1.0

- [x] Provide German and English user interfaces. Language selection and Qt
      translation catalogs are included; the German catalog contains all UI
      messages.
- [x] Add a desktop launcher and file associations.
- [x] Provide installation packages. A reproducible Debian package build is
      available under `packaging/build-deb.sh`.
- [x] Run stability and long-duration playback tests. Playback regression tests
      passed 100 consecutive runs; the application remained alive for 60
      seconds in an offscreen runtime test.
- [x] Verify Qt5.15 and Qt6.4 compilation. Qt6 runtime smoke testing remains
      dependent on an OpenGL-capable display (the available offscreen plugin
      cannot host `QOpenGLWidget`).

## Bugs

- [x] Remove the outdated F6 and F8 instructions from the demo.

- [x] Investigate the reported freeze after typing “Go!” on slide one,
      selecting it and clicking Bold. Repeated automated selections and
      further typing worked on X11 and Wayland. The freeze remains unconfirmed;
      formatting-bar updates are now reentrancy-guarded and restore editor focus.
- [x] Give the editor initial text focus and reflect the selected text format
      when selecting backwards across a formatting boundary.
- [x] Navigation during a break changed the slide behind the break screen.
      Lock slide and deck navigation in all three windows until resume.
- [x] Adding an AI provider crashed because settings callbacks retained
      references to constructor-local state. Provider settings now use
      lifetime-safe shared state captures.
- [x] Ignore and remove missing or unreadable presentations from the persisted
      presentation list so startup does not show repeated stale-file warnings.
