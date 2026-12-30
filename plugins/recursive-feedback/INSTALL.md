# Recursive Feedback: install and use

Recursive Feedback is the Wingie2's third mode as a plugin, with 2 to 8 feedback loops that can modulate
each other. Each loop is a delay, ring modulator, reverb, filter and VCA, going back into the delay. A compressor inside each
loop keeps it from running away. With two loops and **cross** at zero it is the Wingie2.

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

It can sustain for ever. **loop** off fades a loop out, **clear** empties it.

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
| loop | Mode + C | this loop on / off |
| input | tap Mode | closes the input; the loop plays on |
| retune | Mode + A | moves the carrier to a new random pitch (swells do this too) |
| clear | Mode + D# | silences the loop |
| input stereo / mono | Mode + B | mono sends left + right mixed into every loop; stereo sends left to loops 1, 3, 5, 7 and right to 2, 4, 6, 8 |
| tempo own / Live | Mode + D (ping) | Live: delay times follow the set's tempo |

Double-click a slider to reset it. Click a number to type a value (`1 1/2`, `3/8`). Drag the bottom right
corner to resize the window. Rest the mouse on a control for a short explanation.

The discs show the loops: each ring is one trip through the delay, newest in the middle. With more than two
loops, click a disc to see the controls of its pair below.

## More loops, and how they modulate each other

1. Choose the number of **loops**, 2 to 8. A new loop starts empty.
2. Leave the matrix on **ring**: 1 acts on 2, 2 on 3, and the last one on 1.
3. Raise **cross**. At zero the loops are separate; higher, they act on each other more strongly.
4. Turn **character**. Slow: a loop that swells pushes the next one down and drifts its pitch, so they take
   turns. Fast: they modulate each other at audio speed, up to one loop's sound being the next one's carrier.

The **matrix** has a row for each sender and a column for each receiver. **ring**, **pairs** and **all** are
ready-made. To make your own, pick a kind below the matrix and click or drag over cells. The same kind again
switches a cell off. Changing a ready-made patch copies it to **own**.

| kind | what the sender does to the receiver |
|---|---|
| auto | what the **character** knob says |
| tone | its sound replaces the sine as ring mod carrier (keep the receiver's **ring mod** up) |
| pitch | moves the carrier: slow drift, or FM when **character** is high |
| level | pushes the receiver down when it swells, then lets go |
| time | bends the delay time, like tape |
| feed | its sound goes into the receiver's delay |

## Sending loops to other tracks and outputs in Live

| output | main output | Out 2 | Out 3 | Out 4 | Out 5 to 8 |
|---|---|---|---|---|---|
| stereo mix | all loops, spread left to right | | | | |
| pairs | loops 1 + 2 | 3 + 4 | 5 + 6 | 7 + 8 | |
| separate | loop 1 | loop 2 | loop 3 | loop 4 | loops 5 to 8 |

Stereo mix is the one for headphones or two speakers.

**Eight speakers on an 8-output audio card**

1. In **Settings > Audio > Output Config**, switch on 1/2, 3/4, 5/6 and 7/8.
2. In the plugin choose 8 **loops** and **output: pairs**. In pairs, the odd loop is on the left and the even
   loop on the right, so every loop gets a speaker of its own.
3. Set the plugin track's **Audio To** to **Ext. Out**, **1/2**.
4. Make three audio tracks. On each, set the upper **Audio From** box to the plugin's track and the lower box to the
   plugin's **Out 2**, **Out 3** or **Out 4**. Set **Monitor** to **In**.
5. Set their **Audio To** to **Ext. Out** 3/4, 5/6 and 7/8.

**Effects or recording for each loop:** choose **output: separate** and make one audio track per loop in the same
way, with **Out 2** to **Out 8**. Put effects on those tracks, or arm them to record. To send single loops to single
speakers, also switch on the mono outputs in **Output Config**.

The dry input (**mix** below 100 %) goes to every output in use. Set **mix** to 100 % for loops only.

**Not confirmed yet:** Ableton describes these steps for instruments with several outputs. Whether Live also lists the
extra outputs of an audio effect has not been tested. If **Out 2** and up are missing from the lower **Audio From**
box, stay on **stereo mix**, where every loop is heard on the main output.

## Automation and MIDI

Every control can be automated or mapped. The plugin has more parameters than Live shows by itself, so Live's device
panel starts empty: open it with the small triangle, press **Configure**, and click the controls you want in the
plugin's window.

To play the carriers from a clip or keyboard, add a MIDI track, set **MIDI To** to the track with Recursive
Feedback, and choose the plugin in the box below. C4 = MIDI note 60 (Live calls it C3). With
**midi** on **all** every note sets every loop; on **by ch**, channel 1 plays loop 1, channel 2 loop 2, and so on.

### Map a MIDI controller

There are two ways, and you can use both.

**In Live:** press **MIDI** at the top right of Live, click a control in the device panel (after **Configure**), and
move a knob. This needs no routing.

**In the plugin**, for everything at once and for mappings you can reuse:

1. Add a MIDI track, set **MIDI From** to your controller and **Monitor** to **In**. Set **MIDI To** to the track with
   Recursive Feedback, and choose the plugin in the box below.
2. In the plugin press **map midi**. Everything you can map gets a frame. Matrix cells can be mapped too. For the
   controls of loops 3 to 8, click their disc first.
3. Click a control, then move a knob or hit a pad. The knob's number appears on the control.
4. Press **map midi** again when you are done.

A knob sets the control. A pad switches it on and off, takes the next step, or presses it. The mapping is saved with the
Live set. **save file** and **load file** carry it to another set, or to and from the browser version: both use the same
files.

Live saves all settings with the set. The sound inside the loops is not saved.

## Compared with the Wingie2

With two loops and **cross** at zero, the plugin gives exactly the same samples as the firmware's code at 44.1 kHz. At other rates the plugin
converts to 44.1 kHz and back, and reports its delay (1.5 to 5 ms) so Live lines it up. The Wingie2's own
microphones, preamp and converters are not modelled.

## Try ideas in the browser first

`prototype/recursive-feedback.html` is the same sound engine and screen as one web page. Open it in Chrome; nothing
to install. It takes a test sound, an audio file or a live input, plays each loop to its own output of the audio
card, records to WAV, and has sliders for the strengths behind **cross**. **copy settings** turns everything you
dialled in into text. After changing `source/Engine.h` or `apps/dld/recursive.h`, run `prototype/build.sh` and reload.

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
