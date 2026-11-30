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
