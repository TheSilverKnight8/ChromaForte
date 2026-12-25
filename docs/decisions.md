# Decisions made by Claude Code

`SPEC.md` is Caleb's and says what the app does. This file records the stage plan, Caleb's answers, and every choice left to the builder, so Caleb can read it, test it and change it. Anything about *what* the app does that is not here or in `SPEC.md` is asked first.

## Build stages (proposed by Claude Code)

Each stage ends at a test checkpoint. Each stage starts with its open questions for Caleb. Caleb has started Stage 1; the later stages are the proposal.

1. **Hidden voices test** (SPEC: Build first). **(done, merged)**
2. **The app:** installable, piano only, named Chromaforte, for Windows and Mac. **(done, merged)** The Windows version is still to come.
3. **Notation:** the rest of SPEC 3.1 to 3.4, with the mouse and the keyboard, and the snap spacing setting. **(done, merged)**
4. **Written markings** (SPEC 3.5). **(in progress)**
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
| Stage 2 | Approved: "Merge Stage 2 and start Stage 3." |
| Logo and themes | Caleb's own colors: cream `#faeeda`, navy `#002657` and red `#fc3f3f`. |
| Stage 3: typing a letter where a note already starts | It replaces the note if the length is the same. A different length goes in alongside. |
| Stage 3: rests in scores made in MuseScore | They follow the rest rule as soon as the score opens. The file only changes when it is saved. |
| Stage 3 | Approved: "Merge Stage 3 and start Stage 4." |
| Making a selected note longer, up to the next note | The next note stays and the two overlap. |
| Stage 4: crescendo and diminuendo hairpins | Same as dynamics: one staff by default, with the option to apply them to both. |
| Stage 4: una corda, tre corde and the sostenuto pedal | Added to the Keyboard palette, and they play back. Una corda is a softer version of the normal sound. |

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
| Icon and start screen | A forte sign in Caleb's colors, drawn from MuseScore's own openly licensed fonts. | MuseScore's name and logo are its trademarks; the code license does not cover them. |
| Version | Chromaforte has its own number: 0.2.0 for Stage 2, 0.3.0 for Stage 3. About shows the MuseScore version it is built on. | |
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

## Claude Code's calls in Stage 3 (revisable)

### Colors

| Item | Choice |
| --- | --- |
| Light theme | Cream backgrounds, navy text and icons, red for what is selected or switched on. |
| Dark theme | Navy backgrounds, cream text and icons, the same red. |
| High contrast themes | Still black and white, as they are meant to be, with Caleb's colors only for text, the focus frame and accents. |
| Notes and pages | Black on white, as in print. Selected notes are red, whatever their layer. |

### Entering notes with the keyboard (SPEC 3.3)

| Item | Choice |
| --- | --- |
| After a note is entered | The cursor goes to the end of that note, also when another note starts sooner. |
| Arrow keys while entering notes | The cursor goes through the same places as the mouse: the snap positions, every start and end of a note, and every rest that shows. Moving it changes nothing in the score. |
| Typing a rest (0) | It replaces a note of the same length. Where another note is sounding, a rest would not show, so the cursor moves on by its length. In silence it splits the rest, as in MuseScore. |
| Clicking with a rest, or Shift+click | It replaces the note of the same length, or else the nearest one to the click that starts there. |
| MIDI keyboard | Same rules as typing. |
| Shift+letter | Adds to the chord just entered, as in MuseScore. |

### Selecting with the arrow keys

| Item | Choice |
| --- | --- |
| Left and Right | The next thing that shows on the staff, whatever its layer. With several to choose from, the nearest in pitch. |
| Alt+Up and Alt+Down | Through every note sounding at that moment, then on to the other staff. |

### Rests and tuplets (SPEC 3.2)

| Item | Choice |
| --- | --- |
| A chord moved to the other staff | Counts as sounding on both staves, so neither shows a rest there. |
| Rests inside a tuplet | They hide when a note sounds during any part of them. A tuplet's rest cannot be cut at the point where that note ends. |
| Starting a tuplet where a note is sounding | It goes in alongside. It only replaces a note as long as the whole tuplet. |
| Typing in the middle of a tuplet | The note goes into the tuplet, because such a time cannot be written outside of it. |
| A note split over a barline | Its second half joins a chord of the same length that starts the next measure. |
| Beams over rests | "Join beams" also joins notes over a rest, whatever layers they are in. |

### Snap spacing

| Item | Choice |
| --- | --- |
| Where it is | The magnet button in the note input toolbar: half notes down to 64ths. |
| How it is kept | One setting for the app, not for each score. It starts at eighths and can be changed while entering notes. Shortcuts can be set for each choice in the preferences. |

### Voices taken off the screen (SPEC 3.1)

The voice buttons, the Voices menu, their shortcuts, the voice numbers in the status bar, the voice section of the selection filter, "Same voice" in the selection dialogs, and the voice choices in the preferences and the parts are gone. For dynamics, the four voice buttons became "Both staves" and "This staff". The rest of the options for dynamics belong to Stage 4.

### Fixes in MuseScore's own code

The random typing test found these with hidden layers on.

- Opening a file could put rests on top of notes, and so lose them, when the first rests of a tuplet were invisible (`Measure::checkMeasure`).
- A tuplet with nothing visible in it was saved as an empty tuplet, which cannot be opened again (`TWrite::writeTupletStart`).
- A crash when closing a score in which the only note of a tuplet had been replaced (`RemoveElement::cleanup`).
- Entering a note after a tuplet in the same layer could remove the tuplet's last rest (`Score::expandVoice`).
- A note that ran over the end of a tuplet, or was split into tied notes inside one, could lose its place in the tuplet (`Score::makeGap`, `Score::setNoteRest`).

## Known limits

- Making a selected note longer only overwrites the next note when both are in the same hidden layer. What it should do is a question for Caleb.
- The drum set editor still mentions voices. Chromaforte only opens drum staves from other files.
