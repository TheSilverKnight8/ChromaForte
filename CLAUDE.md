# Notes for Claude Code

`SPEC.md` is Caleb's. It holds what the app does. Follow it and do not add features that are not in it.

- The ideas are Caleb's; the design and implementation are the builder's. When a question is about *what* the app should do and `SPEC.md` does not answer it, ask Caleb before building it. The builder's choices and Caleb's answers are recorded in `docs/decisions.md`.
- Anything `SPEC.md` does not list works as in standard MuseScore 4.
- Build in the stages listed in `docs/decisions.md`. Each stage ends at a test checkpoint: Caleb tries it before the next stage starts. Bring each stage's open questions to Caleb before starting it.
- Work on a branch per stage. Ask Caleb before merging to `main`.
- A Mac build of `main` (`.github/workflows/mac.yml`) is offered to every installed copy as an update, so ask Caleb before starting one. Raise `CHROMAFORTE_VERSION` in `version.cmake` first.
- Updates are signed with Caleb's repository secret `UPDATE_SIGNING_KEY`; never ask for it. Its public half is `buildscripts/packaging/macOS/update_public_key.txt`: never change it, or installed copies stop updating.
- This project is independent of Caleb's other projects. The only link is the workflow.
- This is a fork of MuseScore Studio 4.7.8 (GPL-3.0): keep `LICENSE.txt`, MuseScore's copyright notices and its credits. The first commit is MuseScore's source without its `.github` folder. Keep changes to MuseScore's own files small, so that a newer MuseScore can be merged in later.
- The user never sees, picks or manages voices. The code for that is `src/engraving/dom/hiddenlayers.{h,cpp}`, behind `MScore::hiddenLayers`: on in the app, off in MuseScore's own tests.
- Never write a voice count or a track number as a plain number (`4`, `element(4)`). Use `VOICES`, `staff2track()` and `track2voice()`. In files, tracks go through `trackToFile()` and `trackFromFile()`.
- All of `engraving_tests` must pass, MuseScore's own tests included. The Stage 1 tests are `src/engraving/tests/hiddenlayers_tests.cpp`; they enter notes by position on the page, as the mouse does, and never pick a voice.
