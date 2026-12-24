# Chromaforte: Design Doc

## 1. Overview
- The app is named **Chromaforte**
- A sheet music editor that replaces MuseScore, for piano only
- **Anything not listed in this doc works as it does in standard MuseScore 4**
- No other instrument families

Items marked **[Claude's call]** were decided by Claude at the user's request and accepted by the user.

## 2. Platform and base
- **[Claude's call]** Built as a fork of MuseScore Studio, not from scratch
- **[Claude's call]** Desktop app for Windows and Mac
- MuseScore Studio is licensed under GPL 3.0. If the app is shared, its source code has to be shared under the same license.

## 3. Notation

### 3.1 No voices
- The user never sees, picks or manages voices
- Notes of different lengths can be placed together on one staff (for example, an eighth note under a quarter note)
- **[Claude's call]** The app may sort notes into internal layers itself, with no limit of four
- **[Claude's call]** Ties and beams can join any notes on the same staff

### 3.2 Rests
- Judged separately for each staff
- A rest appears only when no note is sounding on that staff, whatever the lengths of the notes
- Example: with an eighth note under a quarter note, no rest follows the eighth, because the quarter is still sounding

### 3.3 Note entry
- Same as MuseScore: split the rest, then place the note where the rest is
- Where a note is already sounding and no rest shows, the new note snaps to the positions that a rest split would have given
- **[Claude's call]** Snap spacing is its own setting. It starts at eighth notes and can be changed at any time.
- **[Claude's call]** Selecting a note shorter than the snap spacing makes snapping finer to match it

### 3.4 Stems
- **[Claude's call]** Notes that start together with different lengths get opposite stems
- **[Claude's call]** Stems can be flipped by hand

### 3.5 Written markings
- All written markings stay on the sheet music and play back from it, including dynamics, pedaling and ornaments
- The top and bottom staves can have their own dynamics
- **[Claude's call]** A new dynamic applies to one staff by default, with an option to apply it to both
- MuseScore 4.4 and later can already assign a dynamic to one staff

## 4. Sound
- A more extensive piano sound library than MuseScore's
- **[Claude's call]** Default piano: Salamander Grand (CC-BY 3.0, credit required)
- **[Claude's call]** Other pianos can be added

## 5. Performance editor
- For techniques that are not written on the sheet music, so recordings sound less sterile without cluttering the score
- **[Claude's call]** A separate tab
- **[Claude's call]** Controls rubato (as a tempo curve), note timing, loudness (touch) and note length
- **[Claude's call]** Never changes the sheet music
- **[Claude's call]** The result can be exported as audio

## 6. Piano roll
- The app has a piano roll viewer
- **[Claude's call]** It sits below the score
- **[Claude's call]** Changing a note's pitch or written length in the piano roll updates the score
- **[Claude's call]** Small timing and loudness changes stay in the performance editor and leave the score alone

## 7. Build first
- **[Claude's call]** Test hidden voices before building anything else. MuseScore is built around voices, so this is the biggest risk.
- The test should show:
  - An eighth note placed under a quarter note without choosing a voice
  - Correct rests (section 3.2)
  - A note entered partway through a held note (section 3.3)
  - A tie and a beam between notes that would have been in different voices

## 8. Not specified (for code)
- How notes are stored and sorted into internal layers
- Stem direction when overlapping notes start at different times
- Whether the app can play Salamander Grand's SFZ format directly or needs it converted (not yet checked)
- How files stay compatible with MuseScore
- Visual design
