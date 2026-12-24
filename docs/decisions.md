# Decisions made by Claude Code

`SPEC.md` is Caleb's and says what the app does. This file records the stage plan, Caleb's answers, and every choice left to the builder, so Caleb can read it, test it and change it. Anything about *what* the app does that is not here or in `SPEC.md` is asked first.

## Build stages (proposed by Claude Code)

Each stage ends at a test checkpoint. Each stage starts with its open questions for Caleb. Caleb has started Stage 1; the later stages are the proposal.

1. **Hidden voices test** (SPEC: Build first). **(done, merged)**
2. **The app:** installable, piano only, named Chromaforte, for Windows and Mac.
3. **Notation:** the rest of SPEC 3.1 to 3.4, with the mouse and the keyboard, and the snap spacing setting.
4. **Written markings** (SPEC 3.5).
5. **Sound** (SPEC 4).
6. **Performance editor** (SPEC 5).
7. **Piano roll** (SPEC 6).
8. **Tuning** from Caleb's use.

## Caleb's answers

| Question | Answer |
| --- | --- |
| Workflow | The same as Caleb's other projects. |
| Stage 1, on MuseScore 4.7.8, with 16 hidden layers for each staff | "Start Stage 1." |
| Repository | `TheSilverKnight8/ChromaForte`, created by Caleb. |
| Stage 1 | Approved: "Merge Stage 1 and start Stage 2." |
| Stage 2: which instruments a score can have | All keyboards: piano by default, with MuseScore's other keyboard instruments still available. |
| Stage 2: opening a file with other instruments | "You decide." Claude Code's choice: it opens unchanged, and other instruments cannot be added. |
| Stage 2: MuseScore's online features | Leave them all out. |
| Stage 2: which computer Caleb tries it on | Mac. Windows comes once the Mac version works. |

## Claude Code's calls in Stage 1 (revisable)

### Layers (SPEC 8: how notes are stored and sorted into internal layers)

| Item | Choice | Why |
| --- | --- | --- |
| Storage | MuseScore's own voices, raised from 4 to 16 for each staff and hidden. | Everything MuseScore already does with voices (layout, playback, undo, saving) keeps working. |
| Sorting | A new note joins a chord of the same length that starts at the same time. Otherwise it goes in the first layer that is free for its whole length. | The simplest rule that never changes a note already there. |
| All 16 layers full | The note is refused. | It takes 16 different lengths or overlapping notes at one moment on one staff. The number can be raised. |
| Rests | After every change, the app compares each changed staff with the notes sounding on it and corrects the rests, in the same undo step. The first layer holds every rest that shows. | SPEC 3.2. |

### Beams and ties

| Item | Choice | Why |
| --- | --- | --- |
| Automatic beams | Beam groups follow MuseScore's rules, but across layers. Where two lines of notes run at once, each note continues from the one nearest in pitch. | The order in which notes were entered should not change how the score looks. |
| Beams by hand | With several notes selected, MuseScore's "Join beams" joins exactly those notes, even when they overlap in time. | SPEC 3.1. |
| Ties | MuseScore's tie command already finds the next note of the same pitch in any voice, so it is unchanged. | |

### Stems (SPEC 8: overlapping notes that start at different times)

| Item | Choice |
| --- | --- |
| Two notes that start together | The higher one points up, the other down (SPEC 3.4). |
| Three or more lengths that start together | The highest points up, the others down. |
| Overlapping, starting at different times | Up if it is higher than everything sounding with it, otherwise down. |
| Stem flipped by hand | Stays as set, and a note that starts with it takes the opposite direction. |
| Beamed notes | Decided once for the whole beam, by comparing all its notes with the notes sounding with them. |

### Snapping (SPEC 3.3)

| Item | Choice |
| --- | --- |
| Where the mouse can go | A shown rest gives one position, its start, as in MuseScore. A place where a note is sounding gives the snap spacing, counted from the start of the measure, plus every place where a note starts or ends. |
| Selected note with dots | The dots do not count: a dotted 16th snaps to 16ths. |

### Files

| Item | Choice | Why |
| --- | --- | --- |
| Voice and track numbers in files (MuseScore files and MusicXML) | Written the way MuseScore writes them for its four voices. Layers 5 to 16 get numbers after those. | Scores from MuseScore open correctly. How a score with more than four layers should open in regular MuseScore is not decided (SPEC 8). |
| Parts | A part always shows every layer. MuseScore's choice of voices for a part is ignored. | There are no voices to choose from. |

### Fixes in MuseScore's own code

The random editing test found these with hidden layers on. They were not tested for in standard MuseScore.

- A note that crosses a barline could overwrite a later note of the same voice in the next measure (`Score::setNoteRest`, and the same in paste and in changing a note's length).
- Making room for a note counted an empty stretch of a voice twice, so the note could run past the barline (`Score::makeGap`).
- A crash after undo: a note kept pointing at a piece of a beam that was gone (`ChordRest::setBeam`).

### MuseScore's own tests

All of them run with hidden layers off, to show that nothing else changed. Two kinds of edits were needed:

- Tests that named the second staff as "track 4" now say `1 * VOICES`.
- Three expected results changed, each because MuseScore leaves out notes that need a fifth voice on a staff and Chromaforte keeps them: the Implode command (`implodeScore`) and two MusicXML imports (`voiceMapper1`, `voiceMapper3`).

One MusicXML test fails, `inferredTechnique`. It guesses a playing technique from words such as "con sord" by taking the first match from an unordered list, so its result seems to depend on the compiler. It has not been run on the unchanged source to confirm that.

## Claude Code's calls in Stage 2 (revisable)

### Name and look

| Item | Choice | Why |
| --- | --- | --- |
| Icon and start screen | A forte sign on a colour gradient, drawn from MuseScore's own openly licensed fonts. | MuseScore's name and logo are its trademarks; the code license does not cover them. |
| Version | Chromaforte has its own number, 0.2.0 for Stage 2. About shows the MuseScore version it is built on. | |
| Settings | Kept apart from MuseScore's, and scores are saved in Documents/Chromaforte by default. | Both apps can be installed together without changing each other. |
| Files | Scores are saved as `.mscz`, MuseScore's own type. Double-clicking one still opens MuseScore when both are installed. | Stage 1 keeps files readable by MuseScore. |

### Instruments

| Item | Choice |
| --- | --- |
| New score | Starts with a piano already chosen. MuseScore's 18 keyboard instruments can be added or chosen instead. |
| Templates | The four piano ones: treble clef, bass clef, grand staff and piano. |
| Scores with other instruments | Open unchanged, from MuseScore files, MusicXML and MIDI. |
| Scores that used Muse Sounds | Open and play with MuseScore's basic sounds. Saving them in Chromaforte stores the basic sounds. |

### Online features left out

| Left out | Note |
| --- | --- |
| MuseScore.com and Audio.com: signing in, saving, publishing, sharing | |
| Muse Sounds: the download page and the sounds themselves | Chromaforte does not load Muse Sounds that are already on the computer. |
| Learn tab, and the video and Muse Sounds pages at first start | |
| Update notices and the welcome window | They advertise MuseScore and its services. |
| "Convert" (PDF to score) | It is done by MuseScore.com. |
| "Ask for help" in the Help menu | It posts to MuseScore's forum. The link to MuseScore's handbook stays. |

"Check for language updates" in the preferences still gets translations from MuseScore.

### Mac version

| Item | Choice | Why |
| --- | --- | --- |
| Building | By GitHub, only when a commit message contains `[mac build]` or the workflow is started by hand. The app appears on the repository's Releases page. | Mac build time comes out of the account's monthly allowance. |
| Macs | One app for Apple and Intel chips. | |
| Signing | Without a paid Apple certificate. macOS asks to allow the app once, in System Settings > Privacy & Security. | |

## Not done yet, for Stage 3

- Typing a letter where a note already is replaces it, as in MuseScore. Whether that should place a note alongside instead is a question for Caleb.
- The snap spacing has no control on the screen yet. It starts at eighths.
- MuseScore's voice buttons, menus and shortcuts are still there.
- Opening a MuseScore file leaves its rests as they are until a measure is edited.
- A chord moved to the other staff still counts as sounding on the staff it belongs to.
- Beams over rests are only joined within one layer.
- When a note is split over a barline, its second half can stand next to another chord of the same length instead of joining it.
