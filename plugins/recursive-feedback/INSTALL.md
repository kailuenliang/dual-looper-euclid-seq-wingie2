# Recursive Feedback: install and use

Recursive Feedback is the Wingie2's third mode as a plugin: two feedback loops (left and right), each one
delay, ring modulator, reverb, filter and VCA, going back into the delay. A compressor inside each
loop keeps it from running away. It runs the same loop code as the Wingie2 firmware.

![Recursive Feedback](../../docs/recursive-feedback-plugin.png)

You need a Mac with macOS 11 or later (Apple Silicon or Intel) and Ableton Live 11 or 12.

## Install

1. Quit Live.
2. Open Terminal, type `bash ` (with the space), drag `install.sh` from this folder into the window, press Return.
   It copies the VST3 and Audio Unit into your own plug-in folders and the standalone app into `~/Applications`.
3. Open Live. In **Settings > Plug-Ins**, switch on **Use VST3 Plug-In System Folders**.
4. In Live's browser, open **Plug-Ins > VST3 > kailuenliang** and drag **Recursive Feedback** onto an audio
   track, a return track, or after an instrument.

Without Terminal: copy `Recursive Feedback.vst3` to `~/Library/Audio/Plug-Ins/VST3` and
`Recursive Feedback.component` to `~/Library/Audio/Plug-Ins/Components` (in Finder: Go > Go to Folder).

The plugin is not notarised by Apple. If macOS says it can't check it, run `install.sh` (it clears the
"downloaded" mark), or allow it in **System Settings > Privacy & Security**.

**Not in the browser?** Switch the VST3 setting off and on again to rescan. Use either the VST3 or the
Audio Unit, not both; the VST3 is the one to prefer in Live.

**Uninstall:** delete those two files and `~/Applications/Recursive Feedback.app`.

## First sound

Put it on a track that is playing something. Raise **loop gain** until the sound keeps going, then switch
**input** off: the loop plays on by itself. On a return track, set **mix** to 100 %.

It can sustain for ever. **loop** off fades a side out, **clear** empties it.

## Controls

| on screen | on the Wingie2 | what it does |
|---|---|---|
| mix | Mix fader | dry input / loops, both full in the middle |
| loop gain | Decay fader | low dies away, high keeps going |
| input feed | Volume fader | how much of the input goes into the loops |
| carrier, octave | keys, octave switch | pitch of the ring modulator's carrier |
| filter overtone, glide | Mode + F, then keys; Mode + G | resonant filter in the loop on overtone 1 to 12 of the carrier, and how slowly it moves there |
| delay | Mode + Decay fader | time round the loop in 1/8 beats, up to 8 beats (11.9 s at most; the Wingie2 has about 1.5 s) |
| ring mod | Mode + Mix fader | 0 % = plain echo, 100 % = full ring modulation each trip |
| reverb | Mode + Volume fader | reverb inside the loop |
| compressor | Mode + E | light, medium, hard, max |
| loop | Mode + C | this side on / off |
| input | tap Mode | closes the input; the loop plays on |
| retune | Mode + A | moves the carrier to a new random pitch (swells do this too) |
| clear | Mode + D# | silences the loop |
| input stereo / mono | Mode + B | mono sends left + right mixed into both loops |
| tempo own / Live | Mode + D (ping) | Live: delay times follow the set's tempo |

Double-click a slider to reset it. Click a number to type a value (`1 1/2`, `3/8`). Drag the bottom right
corner to resize the window. Rest the mouse on a control for a short explanation.

The discs show the loops: each ring is one trip through the delay, newest in the middle.

## Automation and MIDI

All 31 parameters appear in Live's device panel (open it with the small triangle) and can be automated or mapped.

To play the carriers from a clip or keyboard, add a MIDI track, set **MIDI To** to the track with Recursive
Feedback, and choose the plugin in the box below. C4 = MIDI note 60 (Live calls it C3). **midi notes to**
picks whether every note sets both sides, or channel 1 left and channel 2 right.

Live saves all settings with the set. The sound inside the loops is not saved.

## Compared with the Wingie2

The loops give exactly the same samples as the firmware's code at 44.1 kHz. At other rates the plugin
converts to 44.1 kHz and back, and reports its delay (1.5 to 5 ms) so Live lines it up. The Wingie2's own
microphones, preamp and converters are not modelled.

## Build it yourself

Needs Xcode and CMake (`brew install cmake`). JUCE 9.0.7 is downloaded on the first build.

```
cd plugins/recursive-feedback
cmake -S . -B build -G Xcode
cmake --build build --config Release --target RecursiveFeedback_VST3 RecursiveFeedback_AU RecursiveFeedback_Standalone
./pack_mac.sh build
./install.sh
```

The loop itself is `apps/dld/recursive.h`, shared with the firmware: change it there and both follow.

## Licence

The source is GPLv3 like the rest of this repository. It is built with JUCE under the AGPLv3, so if you pass
the plugin on, the AGPLv3 applies and the source has to be available. Closed-source distribution would need
a commercial JUCE licence. Fonts: Urbanist and Inter Tight (SIL Open Font License, see `fonts/`).
