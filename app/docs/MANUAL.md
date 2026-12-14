# ANTHEM

ANTHEM is one voice: a monophonic supersaw lead for the M-VAVE FM-1, with the whole instrument spent on it. Banks of
free-running saws are stacked in four layers (the main bank, one an octave up, a sub and an air layer), pushed
through a driven filter, then widened, gated in time, echoed and put in a large reverb. It plays one note at a
time, and it is meant to be the lead line of a track: play it from its own keys, or from a sequencer or a computer,
where every control answers a MIDI controller.

![ANTHEM's screen while a note sounds: the name and the note at the top, ridges of the sound's wave across the middle, six bars for the knobs at the bottom](img/screen-playing.png "ANTHEM playing")

ANTHEM has a companion, FLOOR, which plays everything else in a dance track (kick, bass, drums, pad, pluck and
risers). Two FM-1s, one with each, make a whole track; one FM-1 can hold either in turn.

---

## Contents

1. Install
2. The screen
3. The keys
4. The six pages of knobs
5. Sounds and saving
6. The gate, the delay and tempo
7. MIDI
8. Other firmwares on the same FM-1
9. Troubleshooting

---

## 1. Install

Open the Install page in Chrome or Edge with the FM-1 connected by USB, and follow it. You install at your own
risk; the installer can put M-VAVE's own firmware back. To try ANTHEM first, the emulator runs the same code in
your browser, with sound.

ANTHEM uses USB and the TRS MIDI input. It has no Bluetooth.

## 2. The screen

![ANTHEM at rest: the name, the page's name and the sound's name, and the six knobs' bars](img/screen-ready.png "ANTHEM at rest")

- **At the top:** the name, and the note that is sounding.
- **In the middle:** the sound drawn as ridges, one behind another. They are the voice's own wave, so they change
  with the detune, the filter and the layers as you turn them.
- **At the bottom:** six bars, one for each knob of the page you are on, laid out as the knobs are (K1 K2 K3 above,
  K4 SELECT ALGO below). When nothing has moved for a moment, the page's name and the sound's name show here.

## 3. The keys

The keys play one note at a time. A new key takes over from the one held; let it go and the held one returns.

- **Velocity** makes a note louder and brighter. VELOCITY on the MOTION page sets how much.
- **Pressure:** lean on a held key to open the filter and bring in vibrato. PRESSURE FILTER and PRESSURE VIBRATO on
  the MOTION page set how much of each.
- **OCT-** and **OCT+** move the keys an octave, two each way.
- **Glide:** with GLIDE up, a note played while another is held slides to its pitch. GLIDE ALWAYS makes every note
  slide.

## 4. The six pages of knobs

Six buttons choose what the six knobs turn. The button of the page you are on stays lit, and the bars on the
screen are that page's.

| Button | Page | K1 | K2 | K3 | K4 | SELECT | ALGO |
|---|---|---|---|---|---|---|---|
| HOME | MAIN | Detune | Cutoff | Drive | Space | Layers | Delay |
| ENV | ENVELOPE | Attack | Decay | Sustain | Release | Filter env | Filter decay |
| LFO | MOTION | Vibrato | Vibrato rate | Pressure filter | Pressure vibrato | Glide | Velocity |
| FX | EFFECTS | Delay repeats | Delay time | Reverb size | Width | Resonance | High-pass |
| ARP | GATE | Gate | Gate pattern | Gate rate | Tempo | Glide always | Bend range |
| EDIT | LAYERS | Saw mix | Octave | Octave detune | Sub | Air | Wheel vibrato |

![The LAYERS page: its six controls and their bars](img/page-layers.png "The LAYERS page")

What the less obvious ones do:

- **Detune** spreads the saws of each bank apart; **Layers** brings in more of them. Together they are the size of
  the sound.
- **Space** is how much reverb; **Delay** how much echo.
- **Saw mix, Octave, Sub, Air** are the levels of the four layers. **Octave detune** spreads the upper bank on its
  own.
- **High-pass** thins the low end so a bass has room under the lead.
- **Width** is how far the sound reaches across the two speakers. The low end stays in the middle.
- **Wheel vibrato** is how much vibrato a modulation wheel brings.

## 5. Sounds and saving

The **PRESET** knob steps through fourteen sounds: six that are built in (ANTHEM, GATED, SWELL, PLUCK, ACID and
DARK) and eight of your own, USER 1 to USER 8. An empty USER place plays the first sound until you save into it.

**SAVE** lights when there is something to save. Press it and:

- a sound you have changed goes into the USER place it came from, or into the first empty one if it was a built-in
  sound (USER 1 when all eight are full);
- the octave and the sound you are on are kept too, so ANTHEM comes back as you left it.

The built-in six are never overwritten.

## 6. The gate, the delay and tempo

The GATE page chops the sound in time with the music, the trance gate.

- **Gate** is how deep it cuts: at zero there is none.
- **Pattern** chooses one of sixteen rhythms, a bar long.
- **Rate** runs the pattern at half speed, normal speed or double speed (the knob's three thirds).
- **Tempo** is the tempo the gate and the delay count from. A MIDI clock coming in takes over from it, and a
  sequencer's start message puts the pattern at the top of its bar. With no clock, the pattern starts with the
  first note of a phrase.

On the EFFECTS page, **Delay time** is counted in steps of the tempo and **Delay repeats** is how long the echoes
go on.

## 7. MIDI

ANTHEM listens on every channel, over USB and the TRS input. What you play on its keys goes out over USB as notes
and pressure.

- **Notes**, with velocity.
- **Pitch bend**, as far as BEND RANGE says (in semitones).
- **Pressure**, the channel's or a key's: the same as leaning on a key.
- **Controller 1**, the modulation wheel: vibrato.
- **Controllers 120 and 123:** every note off.
- **Clock and start:** the tempo and the top of the bar for the gate and the delay.

Every control is a controller, 0 to 127:

| Controller | Control | Starts at |
|---|---|---|
| 5 | Glide | 0 |
| 20 | Detune | 48 |
| 21 | Layers | 90 |
| 22 | Drive | 20 |
| 23 | Delay | 40 |
| 24 | Filter env | 40 |
| 25 | Sustain | 100 |
| 26 | Filter attack | 0 |
| 27 | Filter decay | 70 |
| 28 | Filter sustain | 60 |
| 29 | Filter release | 50 |
| 30 | Width | 100 |
| 31 | Saw mix | 96 |
| 65 | Glide always | 0 |
| 71 | Resonance | 20 |
| 72 | Release | 45 |
| 73 | Attack | 5 |
| 74 | Cutoff | 100 |
| 75 | Decay | 60 |
| 76 | Vibrato rate | 64 |
| 77 | Vibrato | 0 |
| 85 | Octave detune | 60 |
| 86 | Octave | 80 |
| 87 | Sub | 70 |
| 88 | Air | 40 |
| 89 | High-pass | 54 |
| 90 | Velocity | 30 |
| 91 | Space | 50 |
| 102 | Gate pattern | 0 |
| 103 | Gate | 0 |
| 104 | Gate rate | 64 |
| 105 | Delay repeats | 50 |
| 106 | Delay time | 64 |
| 107 | Reverb size | 90 |
| 108 | Tempo | 78 |
| 109 | Bend range | 2 |
| 110 | Wheel vibrato | 64 |
| 111 | Pressure filter | 50 |
| 112 | Pressure vibrato | 40 |

## 8. Other firmwares on the same FM-1

ANTHEM, FLOOR and BLOOM can take turns on one FM-1 and each keeps what you saved in it. ANTHEM and FLOOR share one small saved block in a part of the FM-1's memory that BLOOM never uses, and each changes only its own half of it.

Installing one of those and coming back does not lose your sounds.

M-VAVE's own firmware is different. Putting it back on the FM-1 and then returning clears what was saved: your sounds
here, and what BLOOM saved too. If you go back to M-VAVE's firmware, expect to start again afterwards.

## 9. Troubleshooting

- **No sound:** turn MASTER up, and check that GATE on the GATE page is not cutting a pattern with nothing in it.
- **The gate is out of step with my sequencer:** send ANTHEM the sequencer's MIDI clock and start.
- **SAVE says it failed:** try again; if it keeps failing, install ANTHEM again from the Install page.
- **Crackles:** ANTHEM uses both of the FM-1's processor cores at about four fifths of what they can do. If one
  core stops, it carries on with one and may crackle with LAYERS high: turn the FM-1 off and on.
