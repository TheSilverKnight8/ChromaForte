# Decisions made by Claude Code

`SPEC.md` is Caleb's and says what the app does. This file records the stage plan, Caleb's answers, and every choice left to the builder, so Caleb can read it, test it and change it. Anything about *what* the app does that is not here or in `SPEC.md` is asked first.

## Build stages (proposed by Claude Code)

Each stage ends at a test checkpoint. Each stage starts with its open questions for Caleb. Caleb has started Stage 1; the later stages are the proposal.

1. **Hidden voices test** (SPEC: Build first). **(done, merged)**
2. **The app:** installable, piano only, named Chromaforte, for Windows and Mac. **(done, merged)** The Windows version is still to come.
3. **Notation:** the rest of SPEC 3.1 to 3.4, with the mouse and the keyboard, and the snap spacing setting. **(done, merged)**
4. **Written markings** (SPEC 3.5). **(done, merged)**
5. **Sound** (SPEC 4). **(done, merged)**
6. **Performance editor** (SPEC 5). **(done, merged)**
7. **Piano roll** (SPEC 6). **(done, merged)**
8. **Tuning** from Caleb's use. **(done, merged)**

After the stages, on Caleb's request:

- **Falling notes** in the piano roll. **(waiting for Caleb's test)**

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
| Stage 4 | Approved: "Merge and start Stage 5." |
| Stage 5: the key and pedal noises recorded with Salamander | They are played. |
| Stage 5: which of Salamander's two tunings | As recorded. |
| Stage 5: recording quality in the download | 16-bit, with every recording kept. |
| Stage 5: scores saved with MuseScore's basic piano sound | They switch to Salamander when they open. The file only changes when it is saved, and the basic sound can still be picked in the Mixer. |
| Stage 5 | Approved: "Merge Stage 5 and start Stage 6." |
| Stage 6: layout of the Performance tab | The sheet music on top, for finding your place, and not editable there. Below it the tempo curve, a bar for each note, and a loudness strip. |
| Stage 6: where the performance is heard | Only in the Performance tab. The Score tab plays the score as written. Audio export asks which of the two to export. |
| Stage 6: repeated sections | Shown in the order they are played, so each time can be shaped separately. |
| Stage 6: performances in one score | One, saved in the same file. |
| Stage 6 | Approved: "Merge Stage 6 and start Stage 7." |
| Stage 7: what can be changed in the piano roll | "nothing; the roll is just for visualization". This takes the place of SPEC 6, where a note's pitch and written length could be changed there. |
| Stage 7: the piano roll when the app starts for the first time | Closed. It opens from the View menu, and the app remembers whether it was open. |
| Stage 7 | Approved: "Merge Stage 7". |
| Stage 8 | "Start Stage 8." |
| Stage 8: what Caleb noticed while using the app | Nothing to change so far. |
| Stage 8: what was left open in earlier stages | The four silent marks and the two tuplet problems. Not the Windows version for now. |
| Stage 8: how stress and unstress sound | Stress is half an accent: one dynamic level louder, for example *mf* to *f*. Unstress is one dynamic level softer. |
| Stage 8: how a slide sounds | On the beat: two quick scale notes from below, then the note. A, B, C for a written C. |
| Stage 8: how a mordent with upper prefix sounds | The upper note, held for a moment, and then a trill until the note ends. |
| Stage 8: faults found in ornaments that already played | Fix both. On short notes an ornament gets quicker, so that it fits. The trills that should hold their first note hold it, at the right pitch. |
| Stage 8: the number of a tuplet when its notes overlap | One for each side, above and below. Never two on the same side. |
| Stage 8: typing a note of another length in the middle of a tuplet | It goes in alongside, as everywhere else. |
| Stage 8 | Approved: "Merge Stage 8". |
| Falling notes | "could we make the piano roll like the piano roll option on MuseHub where the notes fall vertically onto the keys and the keys light up?" |
| Falling notes: the sideways piano roll of Stage 7 | Replaced. |
| Falling notes: colors | One for each hand. Upper staff navy, lower staff red, and each key lights up in its note's color. |
| Falling notes: as played or as written | As played: trills, rolled chords, staccato and repeats fall as they are heard. |
| Falling notes: how much of the keyboard shows | All 88 keys. |
| Falling notes: where | Both in the Score tab and in the Performance tab. Each shows what is heard there, so changes from the Performance tab show only in that tab. |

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
| Version | Chromaforte has its own number: 0.2.0 for Stage 2, 0.3.0 for Stage 3, 0.4.0 for Stage 4, 0.5.0 for Stage 5, 0.6.0 for Stage 6, 0.7.0 for Stage 7, 0.8.0 for Stage 8, 0.9.0 for the falling notes and the tabs, 0.10.0 for the updates. The last digit goes up for a version that only fixes something. About shows the MuseScore version it is built on. | |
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
| MuseScore's update notices and the welcome window | They advertise MuseScore and its services. Chromaforte has its own updates: see [Mac version](#mac-version). |
| "Convert" (PDF to score) | It is done by MuseScore.com. |
| "Ask for help" in the Help menu | It posts to MuseScore's forum. The link to MuseScore's handbook stays. |

"Check for language updates" in the preferences still gets translations from MuseScore.

### Mac version

| Item | Choice | Why |
| --- | --- | --- |
| Building | By GitHub, only when a commit message contains `[mac build]` or the workflow is started by hand. The app appears on the repository's Releases page. | Mac build time comes out of the account's monthly allowance. |
| Macs | One app for Apple and Intel chips. | |
| Signing | Without a paid Apple certificate. macOS asks to allow the app once, in System Settings > Privacy & Security. | |
| Updates | The app looks for a newer version each time it opens, once a day while it stays open, and from **Check for updates…** in the app menu. It shows what it found and installs it only when told to, then restarts. | Caleb: auto-updates, like Board Game Sandbox. |
| Unsaved changes | Updating quits the app the usual way, so it asks about unsaved scores first. With Cancel the app stays open, and the update goes in when it is next quit. | |
| What installs them | [Sparkle](https://sparkle-project.org) 2.11.1 (MIT license), which many Mac apps use. It is added to the app when that is packaged. | MuseScore's own updater only downloads the disk image; replacing the app is left to the user. |
| Which builds | A Mac build of `main` becomes the latest release and is offered as an update. A build of another branch is a test version: it is on the Releases page only. An update is recognised by its build number, so a second build of the same version counts too. | |
| Where they come from | The `appcast.xml` of the latest release. The repository has to stay public: installed copies fetch it without signing in. | Caleb: keep it public. |
| Signature of updates | Every update is signed with Caleb's key, the repository secret `UPDATE_SIGNING_KEY`. The app has the public half (`buildscripts/packaging/macOS/update_public_key.txt`) and refuses anything else. | Without a paid certificate, this is what shows that an update is genuine. |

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
| Typing in the middle of a tuplet | The note goes into the tuplet, because such a time cannot be written outside of it. Since Stage 8 the notes that are there stay, unless the new one has the same length. |
| A note split over a barline | Its second half joins a chord of the same length that starts the next measure. |
| Beams over rests | "Join beams" also joins notes over a rest, whatever layers they are in. |

### Snap spacing

| Item | Choice |
| --- | --- |
| Where it is | The magnet button in the note input toolbar: half notes down to 64ths. |
| How it is kept | One setting for the app, not for each score. It starts at eighths and can be changed while entering notes. Shortcuts can be set for each choice in the preferences. |

### Voices taken off the screen (SPEC 3.1)

The voice buttons, the Voices menu, their shortcuts, the voice numbers in the status bar, the voice section of the selection filter, "Same voice" in the selection dialogs, and the voice choices in the preferences and the parts are gone. For dynamics, the four voice buttons became "Both staves" and "This staff". 
### Fixes in MuseScore's own code

The random typing test found these with hidden layers on.

- Opening a file could put rests on top of notes, and so lose them, when the first rests of a tuplet were invisible (`Measure::checkMeasure`).
- A tuplet with nothing visible in it was saved as an empty tuplet, which cannot be opened again (`TWrite::writeTupletStart`).
- A crash when closing a score in which the only note of a tuplet had been replaced (`RemoveElement::cleanup`).
- Entering a note after a tuplet in the same layer could remove the tuplet's last rest (`Score::expandVoice`).
- A note that ran over the end of a tuplet, or was split into tied notes inside one, could lose its place in the tuplet (`Score::makeGap`, `Score::setNoteRest`).

## Claude Code's calls in Stage 4 (revisable)

### Dynamics and hairpins (SPEC 3.5)

| Item | Choice |
| --- | --- |
| A new dynamic or hairpin | Belongs to the staff it is put on, and changes every note there whatever its layer. "Both staves" in Properties applies it to both, and the reset arrow there goes back to "This staff". |
| MuseScore's Ctrl key when adding a dynamic | It meant "this voice only", so it now does nothing special. |
| Dynamics in files from MuseScore | They keep what they were set to, also "this voice only". |
| A hairpin for both staves | Each staff starts from its own level. In MuseScore the second staff jumps to the level of the first. |
| *sfz* and the like for both staves | The accent is on both, and then each staff goes on with its own level. |
| *fz* | Plays like *sfz*. MuseScore leaves it silent. |

### Pedals

| Item | Choice |
| --- | --- |
| Una corda | One dynamic step softer on both staves, like from *p* to *pp*, until "tre corde". |
| Sostenuto pedal | Holds the notes that are down when it starts, on both staves, until it ends. A held key that is struck again is held again. Notes that come later are not held. |
| Which pedal lines are sostenuto | Those whose text is the "Sost." sign or starts with "sost". Lines from MuseScore files and MusicXML files with that text play this way too. |
| In standard MuseScore | A sostenuto line looks the same but plays as the normal pedal, and una corda and tre corde are plain text. |
| MIDI files | All three pedals are written as real pedal messages. |

### Lines, slurs and arpeggios

| Item | Choice |
| --- | --- |
| Slurs, glissandos, two-note tremolos and "extend to next note" | They go to the next note on the staff that starts when the first one is over, whatever its layer. |
| A slur whose last note is deleted | It ends at the rest that takes the note's place, as in MuseScore. Where a longer note still sounds there is no rest, so it ends at the last note or rest before. |
| Slurs and other lines at the same time on both staves | All of them play. MuseScore drops the first of two that overlap in one instrument. |
| Sustain pedal lines on both staves | The pedal is down as long as one of them says so. |
| Trill line | Belongs to one note: the selected one, or the highest one that starts there. Notes held under it are not trilled. |
| Accents such as *sfz* | Last until the next note or rest starts. |
| A slur with several notes or measures selected | From the first note to the last. Over both staves, one slur for each. |
| Hairpins, pedals and ottavas with a range selected | They cover the selected time on each staff. |
| Arpeggio | Covers all notes that start together on the staff. Its handles take in the other staff. The notes roll one after the other, across both staves. |
| An arpeggio's handle where two layers are out of order | It can take in two chords in one step. |
| Slurs, fermatas and breath marks on overlapping notes | Above for the higher note, below for the lower one. |

### Changing a note's length

| Item | Choice |
| --- | --- |
| A note made longer | The notes after it stay (Caleb's answer). It never joins another chord by itself. |
| A tied note made longer | The notes tied to it are the rest of the same note, so the new length takes their place, as in MuseScore. |
| All 16 layers taken | The change is refused. |
| A two-note tremolo on a note made longer | It is removed, because both notes of it have to be the same length. |

### Fixes in MuseScore's own code

The random marking test found these with hidden layers on. It adds, moves and deletes notes and every kind of marking on both staves. After each change it compares what plays with what a fresh load plays, and at the end with what plays after saving and opening.

- Of two slurs at the same time on two staves, only one played (`SpannerMap::collectIntervals`).
- After a slur changed, or a note was deleted next to an accent, a slur or a tied note, some notes kept their old length or loudness, or sounded twice, until the score was loaded again (`PlaybackModel`).
- Opening a file could make an accent end too early or be missed by a hairpin (`hiddenlayers::prepareAfterReading`).
- A tuplet with a rest that does not show could come back with wrong rests and beams (the same function).
- A note in a tuplet could be made longer than the tuplet (`Score::splitGapToMeasureBoundaries`), or be put on top of a tuplet inside it (`Score::makeGap`).

## Stage 5: what was found out (SPEC 8: can the app play Salamander's files directly?)

- No. MuseScore's own player (FluidSynth) opens `.sf2` and `.sf3` files. Salamander Grand comes as an `.sfz` file with 641 recordings: 16 loudness levels, and separate recordings for key release, pedal noise and string resonance.
- An open-source `.sfz` player, sfizz 1.2.3 (BSD 2-Clause license, allowed in a GPL app), was tried in the build container and plays it: all 16 loudness levels, the whole keyboard, the sustain pedal and the sostenuto pedal.
- FreePats offers the same piano as one `.sf2` file (296 MB). The `.sf2` format has no recordings that start when a key is let go.
- License: Creative Commons Attribution 3.0, both on FreePats and in the `sfzinstruments/SalamanderGrandPiano` repository. The author is Alexander Holm; the retuned version is by Markus Fiedler and the `.sfz` version by kinwie.
- Size: 713 MB as published (48 kHz, 24-bit). 178 MB in 16-bit.

## Claude Code's calls in Stage 5 (revisable)

### How the piano plays (SPEC 4)

| Item | Choice | Why |
| --- | --- | --- |
| Layers | They share one keyboard and one set of pedals. A key stays down as long as one layer holds it, and a pedal line in one layer holds the notes of all. | It is one piano, and the layers do not show. |
| Two layers strike the same key at the same moment | It is struck once, as loud as the louder note. | |
| A layer strikes a key that another layer holds | It is struck again, and stays down until the last note on it ends. | |
| "Let ring" ties | They hold only the notes of their own layer, as in MuseScore. | A pedal would also hold what other layers are playing. |
| Overall loudness | That of the published `.sfz` file, nothing added. Soft and medium notes are about 7 dB softer than MuseScore's basic piano, and *fff* is about as loud. | Salamander has a wider range between soft and loud. Louder would distort in the loudest chords. |
| Glissandos and bends | They bend every note that sounds at that moment. | The player has one bend for the whole piano. |
| Recordings | 24 bits rounded to 16, all 641 of them. No sample is off by more than half a step, except the very peak of two release noises. | |

### Which sound a score gets

| Item | Choice |
| --- | --- |
| Instruments that get Salamander | Piano, grand piano and upright piano. Other keyboards, such as harpsichord and electric piano, keep MuseScore's basic sounds. |
| Older scores | "MS Basic" and its preset "Grand Piano" become Salamander when the score opens. Opening alone does not mark the score as changed. |
| The basic sound picked on purpose | It stays: Chromaforte writes a mark into the sound settings of the files it saves, and only replaces the sound in files without it. |
| A Muse Sounds piano that is not there | Salamander, no longer the basic sound. |
| Loudness, reverb and other Mixer settings of older scores | They stay as they are. |

### Adding other pianos

| Item | Choice |
| --- | --- |
| How | Drag an `.sf2`, `.sf3` or `.sfz` file onto the window, as in MuseScore. Then pick it in the Mixer, under SoundFonts. |
| `.sfz` pianos | The file is copied into the SoundFonts folder with all its recordings. |
| Recordings that are missing | If all are missing, the piano is not added, and a message says why. If some are, the question before adding it says so. |

### How it is built

| Item | Choice | Why |
| --- | --- | --- |
| The recordings | Fetched from the `sfzinstruments` repository and converted each time the app is built. One fixed version, which git checks. | They are too large for this repository. |
| The player | sfizz 1.2.3, kept in this repository, with two repairs: a fast export could cut notes short, and Apple's newer compiler rejected four lines. | |
| Credits | About shows those of Salamander. The licenses of the player and the piano are installed next to the sounds. | CC BY 3.0 asks for credit. |

## Claude Code's calls in Stage 6 (revisable)

### The performance (SPEC 5)

| Item | Choice | Why |
| --- | --- | --- |
| What is saved | For each note only what differs from the score: earlier or later, longer or shorter, louder or softer. For the tempo curve, its points. | When the score changes, the performance follows. A note under a new *forte* gets louder, and keeps its own difference. |
| Earlier or later | Saved in parts of a beat, shown in milliseconds. | It grows and shrinks with the tempo. |
| Notes that are deleted | Their part of the performance goes with them, and undo brings back both. | |
| Older scores, and scores without a performance | Nothing is added to the file. | |
| Undo | One undo history for the score and the performance. | They are one file. |
| Ornaments, tremolos and tied notes | They are one bar. Everything in it moves together. | |
| Repeats turned off in the playback settings | Each measure is shown once, and plays as its first time. | |
| MIDI export | The score as written. | Only audio was asked for. |

### The tempo curve

| Item | Choice |
| --- | --- |
| Range | 40% to 160% of the written tempo. Tempo markings on the score keep working under it. |
| Shape | Smooth through the points, and never past them. It starts and ends at 100% until those two points are moved. |
| Where points go | Anywhere. Close to a note, a beat or a sixteenth they go exactly there. |
| Pedals, breaths, pauses, the count-in and loops | They follow the curve. |

### The Performance tab

| Item | Choice |
| --- | --- |
| Values | A strip between the sheet music and the note bars shows the exact values of what is selected, to type over. It has a button to set notes back to as written. |
| Several notes | Shift-click, drag a box around them, or select all. They change together. When the end of one is dragged, all get longer or shorter by the same percentage. |
| Finding your place | A click on a note in the sheet music selects its bar, and the other way around. In a repeat, it is the time that is nearest to the playback position, or to what is shown. |
| Playback position | It goes to the note that is clicked or changed, as in the Score tab. A click on the measure numbers puts it anywhere. |
| Keys and menus | Play, undo, save and zoom work. Everything that would change the sheet music is off while the tab is open. |
| Audio export | When the score has a performance, the export window has a choice "Version". It starts at what the open tab plays. |

### How it is built

| Item | Choice | Why |
| --- | --- | --- |
| MuseScore's own tempo curves | Not used. Chromaforte stays on MuseScore 4.7.8. | They are in MuseScore's next version, which is not released, and they are drawn on the score itself. |

## Claude Code's calls in Stage 7 (revisable)

The piano roll has changed since then: see the falling notes further down.

| Item | Choice |
| --- | --- |
| Where it is | A panel below the sheet music in the Score tab: View > Piano roll. Like the other panels it can be made higher, moved or closed. It has no key of its own; one can be set in Preferences > Shortcuts. |
| What it shows | The notes as they are written, each measure once, like the sheet music. Changes from the Performance tab do not show here. |
| Tied notes | One bar for the whole sound. |
| Grace notes | Short bars where they are played: on the beat of the note they belong to, or at its end when they are written after it. |
| Ornaments and arpeggios | The written note, as one bar. |
| Notes under an octave line | At the pitch that sounds. |
| Two notes on the same key | The shorter one is drawn over the longer one, with a small gap before and after it. |
| Colors | One color for both staves. Notes selected in the sheet music are red. |
| Following | It goes along with the playback position, and with the selected notes while nothing is playing. |
| Clicking in it | Does nothing. Scrolling and zooming work as in the Performance tab. |
| Height | It shows only the range of the piece, and a little more, so that most pieces fit without scrolling up and down. |
| A pickup measure | It has no number, as in the sheet music. The Performance tab showed the number 1 twice there; that is fixed too. |

## Claude Code's calls in Stage 8 (revisable)

### The marks and ornaments

| Item | Choice |
| --- | --- |
| Where the new sounds are heard | In playback, in exported audio and in MIDI files. |
| When an ornament does not fit | It is played quicker, up to 64 notes in a second. On a note that is shorter still, only the note itself is heard. Ornaments that fit sound as before. |
| Prall down | Its last note was struck three times in a row. It is held now, like the first note of the two trills. |

### Tuplets

| Item | Choice |
| --- | --- |
| Making a note longer in a tuplet | The next notes stay and overlap with it. It can be as long as the rest of the tuplet, as before; a longer length is refused. |
| Making it shorter again | When the notes fit into one tuplet again, they go back into it, and one number is left. |
| A tuplet that is typed in the middle of another | It goes in alongside, by the same rule as a note. |
| A rest that is typed in the middle of a tuplet | Takes the place of what is there, as before. |
| Filling a new tuplet under a note that is written with the same length | The new note goes into the tuplet. An eighth in a triplet is shorter than a normal eighth, so it is not the same length. |
| What a number stands for | All notes of the tuplet on its side. Flipping, hiding or deleting the number goes for all of them. |
| An empty tuplet under a sounding note | Its number shows below, where its notes will be. |

### Fixes

- A new tuplet under a note of the same written length could not be filled: the first note typed into it with the keyboard took the place of the other note.
- An ornament at the very start of a piece could begin before the piece does.

## Claude Code's calls for the falling notes (revisable)

These take the place of the calls in Stage 7, except for where the panel is and that clicking in it does nothing.

| Item | Choice |
| --- | --- |
| How fast the notes fall | At an even speed, so a note is as high as it is long in time. In a slower tempo the same note is higher. Ctrl (Cmd on a Mac) and scrolling, or pinching, makes them closer or wider apart. |
| Colors on a dark background | Bright blue in place of navy, which could not be seen there. Black keys that the upper staff plays light up in the same bright blue in every theme, because the black keys themselves are navy. |
| Three staves (organ) | The first staff is navy, the others are red. |
| Selected notes | An outline in the note's own color, light inside. |
| While nothing is playing | The keys show what sounds at the playback position. Selecting a note goes to it, and scrolling goes through the piece. |
| The same key again right away | It goes dark for a moment (at most 0.06 seconds), so that both strikes can be seen. |
| Bar lines | They fall with the notes, with the bar number at the left. In a repeat it says which time it is, as in the Performance tab. |
| The sustain pedal | Does not keep the keys lit: they show what the fingers do. The sostenuto pedal does keep its keys lit, because the app plays it as longer notes. |
| Chord symbols | Not shown, also when they are played. |
| Notes beyond the 88 keys | The keyboard gets longer for a piece that has them. |
| How it stays smooth | The audio engine sends its place about 40 times a second. Between two of them the notes go on by the screen's own clock. |

## Tabs for scores (Caleb, December 2026)

MuseScore opens a new window for every score. Caleb asked for a way without all these windows and chose tabs: each score gets a tab in the same window, all of them stay open with their own undo history, and playback stops when another tab is chosen.

## Claude Code's calls for the tabs (revisable)

| Item | Choice |
| --- | --- |
| Where the tabs are | In MuseScore's own row of tabs above the score, which was there for parts. It is in the Score tab and in the Performance tab. |
| Parts | Next to their score. Going back to a score shows the part that was open there. |
| Opening a file that is open already | Goes to its tab. |
| Closing the tab that is shown | The next one is shown, or the last one. Home comes when no score is left. |
| Closing a tab in the background | The score that is shown stays. If the other one has changes, it is shown while the question about saving is there. |
| Quitting with several changed scores | Every one is shown with its question, first the one that is open now. Cancel at any of them keeps all scores open. |
| While a question about saving or closing waits | No other score is opened or created, so that the answer can only be about the score it names. |
| "Close other tabs" of a part | Its score stays too, as before. |
| Playback position | Goes to the start when another score is chosen. |
| After a crash | All scores that were open come back. Every new score that has never been saved has its own recovery file; MuseScore has one for each window. |
| Sounds | Only the score that is shown has its instruments loaded, so ten open scores don't need ten times the memory. |

## Fixes in 0.10.1

- Raising or lowering notes moved triplet brackets and pedal lines away from the staff, a little more with each key press. A rest that does not show was pushed away from the notes at every layout, but its old position was not reset first (`RestLayout::layoutRest`, `collectChordsAndRest`). These rests now stay in the middle of the staff. The positions are not saved in the score file, so scores are not harmed.

## Known limits

- The drum set editor still mentions voices. Chromaforte only opens drum staves from other files.
