# Needs test

Features that are built and covered by automated tests, but still need a
check by hand in the app. Tick them off once they've been tried.

## Beatmap data (`beatmap-data`)

- [ ] **BPM changes.** Open a project whose map has more than one red line.
  - The Timeline grid restarts at each red line, and measure lines follow
    its meter (e.g. 3/4).
  - Clicking the Timeline snaps to the grid of the section clicked in.
  - Up/Down in the time box (click the time, or Ctrl+G) steps onto the new
    grid across a red line, in both directions.
  - The toolbar BPM changes as playback passes a red line, and its tooltip
    shows the range (e.g. "120–180").
  - `Beatmap.snap()` and `Beatmap.beats()` in a script land on the same
    ticks as the Timeline.

- [ ] **Update Beatmap from Source.** Change the timing in osu! (move a red
  line or add one), save there, then use Project › Update Beatmap from Source.
  - The Timeline grid moves to the new timing.
  - Output says "Beatmap updated: BPM …", with a range for maps that change BPM.
  - Running the script again uses the new timing and notes in `Beatmap`.
  - Unsaved script edits are untouched.

## Text sprites (`sprites-galore`)

- [ ] **Text in the preview.** Run `SceneApi.text("Hello", { size: 40, outline: { width: 3 } })`
  with a fade, in an open project.
  - The text shows at the right size, sharp at any zoom of the Preview.
  - `generated/sb/text/` in the project has one `hello-….png`; changing the
    text and running again replaces it (the old file is gone).
  - `font: "fonts/x.ttf"` with a font in `assets/fonts/` uses it; a typo in
    the name gives an error on that line with a "Did you mean" hint.
  - `SceneApi.letters("HELLO")` with a staggered fade shows the letters
    where the whole text would be.
  - `SceneApi.text("Hello 世界", { font: "fonts/x.ttf" })` with a Latin-only
    font gives a yellow warning in Output and on the line, naming 世, 界 and
    the font they're drawn in instead; the run still succeeds. The same
    call in a `for` loop gives one warning, not one per pass.

- [ ] **Text in osu!.** Export, then play the map in osu! stable and lazer,
  full screen at 1080p or more.
  - The text is sharp, the same size and place as in the Preview.
  - `scale()` and `scaleVec()` on a text behave as in the Preview, also
    inside a `loop()`.
  - A `trigger()` with a `scale()` on a text (e.g. on HitSoundClap) grows it
    by what the script says, not double.
