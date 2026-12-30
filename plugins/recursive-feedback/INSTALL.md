# Recursive Feedback: install and use

Recursive Feedback comes as an app that runs by itself and as a plugin (VST3 and Audio Unit). Both have the same
sound and the same screen as the browser version: 2 to 8 feedback loops, the pin board, and the Blippoo.

![Recursive Feedback](../../docs/recursive-feedback-plugin.png)

You need a Mac with macOS 11 or later (Apple Silicon or Intel). The plugin is made for Ableton Live 11 or 12.

What every control does is in the [manual (PDF)](https://github.com/kailuenliang/dual-looper-euclid-seq-wingie2/blob/main/docs/Recursive-Feedback-manual.pdf). This page covers installing,
the outputs, and what only the app or the plugin has. Press **?** to see the words; rest the mouse on a control
for a hint.

## Install

1. Quit Live, and Recursive Feedback if it is open.
2. Open Terminal, type `bash ` (with the space), drag `install.sh` from the downloaded and unzipped **Recursive Feedback** folder into the window, press Return.
   (The `install.sh` in the source code folder has no app or plugin beside it.)
   It puts the app into the Applications folder in your home folder, and the VST3 and Audio Unit into your own plug-in folders.

Without Terminal: copy `Recursive Feedback.app` to any folder, `Recursive Feedback.vst3` to
`~/Library/Audio/Plug-Ins/VST3`, and `Recursive Feedback.component` to `~/Library/Audio/Plug-Ins/Components`
(in Finder: Go > Go to Folder).

It is not notarised by Apple. If macOS says it can't check it, run `install.sh` (it clears the "downloaded" mark), or
allow it in **System Settings > Privacy & Security**.

**Uninstall:** delete those three.

## The app

1. Open **Recursive Feedback** in the Applications folder in your home folder. macOS asks for the microphone: say yes if you
   want to use an audio input.
2. Press play (the triangle under the loops). A test sound goes into the loops.
3. Press **?** for the words. Under the line:
   - **sound in**: the test sound, an audio file, or the audio input. You can also drop a file on the window.
   - **sound out**: the audio card, its outputs and inputs, and MIDI. Up to 16 outputs are used. Switch on every pair you need.
   - **record**: a WAV file in Music > Recursive Feedback, with one channel for each output in use.

The same is in the **Sound** menu. With a microphone, use headphones, or it hears the speakers. The app keeps its
settings when you quit; the sound inside the loops is not kept. MIDI controllers work as soon as they are plugged in.

## The plugin in Live

1. In **Settings > Plug-Ins**, switch on **Use VST3 Plug-In System Folders**.
2. In Live's browser, open **Plug-Ins > VST3 > kailuenliang** and drag **Recursive Feedback** onto an audio
   track, a return track, or after an instrument. On a return track, set **mix** to 100 %.

**Not in the browser?** Switch the VST3 setting off and on again to rescan. Use either the VST3 or the
Audio Unit, not both; the VST3 is the one to prefer in Live.

Live saves all settings with the set. The sound inside the loops is not saved.

## Where each loop comes out

Press the small button with the arrow, to the right of the pin board (**out**). The board now shows outputs: a row for each loop, and row
**b** for the Blippoo.

| | |
|---|---|
| first column, **mix** | the stereo mix on outputs 1 + 2, with the loops spread from left to right |
| **1**, **2**, **3** and on | one output of its own |
| both holes of a pair, such as 3 and 4 | the loop on both; the Blippoo in stereo |
| no pin | silent, but still connected to the other loops |

Click a hole to move a loop there. Three buttons below set everything at once: all in the **mix**, **one each** (loop 1 on
output 1, loop 2 on output 2, and so on), or **pair each** (loop 1 on 1 + 2, loop 2 on 3 + 4). The Blippoo then gets the next free
pair. Its own controls have the same row of holes.

- Several loops can share an output. A limiter keeps the sum from clipping.
- A dashed ring means that output is not there: the audio card has fewer, or in Live no track listens to it yet. The loop
  stays in the mix until it is.
- The dry input (**mix** fader below 100 %) is only on outputs 1 + 2.
- Every output can be automated and mapped to MIDI.

**In the app** these are the outputs of the audio card. Eight speakers on an 8-output card: choose the card under **sound
out**, set 8 loops, press **one each**. To give the Blippoo a pair of its own, use six loops.

**In Live** they are the outputs of the plugin:

| on the board | in Live |
|---|---|
| mix, 1 + 2 | the plugin's own track |
| 3 + 4 | Out 2 |
| 5 + 6 | Out 3 |
| 7 + 8 up to 15 + 16 | Out 4 up to Out 8 |

1. Make an audio track. Set the upper **Audio From** box to the plugin's track and the lower box to the plugin's **Out 2**.
   Set **Monitor** to **In**.
2. In the plugin, put a loop on 3, 4, or both. It now comes out of that track: add effects, record it, or set **Audio To** to
   **Ext. Out** 3/4 to send it to the speakers there. (Switch 3/4 on in **Settings > Audio > Output Config** first.)
3. Do the same with **Out 3** and up.

**Not confirmed yet:** Ableton describes these steps for instruments with several outputs. Whether Live also lists the
extra outputs of an audio effect has not been tested. If **Out 2** and up are missing from the lower **Audio From**
box, keep the loops in the mix, and use the app when you want separate outputs.

## Automation and MIDI

Every control can be automated or mapped. The plugin has more parameters than Live shows by itself, so Live's device
panel starts empty: open it with the small triangle, press **Configure**, and click the controls you want in the
plugin's window.

To play the carriers from a clip or keyboard in Live, add a MIDI track, set **MIDI To** to the track with Recursive
Feedback, and choose the plugin in the box below. C4 = MIDI note 60 (Live calls it C3). With **notes** on **all loops** every note
sets every loop; on **channel = loop**, channel 1 plays loop 1, channel 2 loop 2, and so on. In the app a keyboard plays them directly.

**Map a controller:**

1. In Live only: add a MIDI track, set **MIDI From** to your controller and **Monitor** to **In**. Set **MIDI To** to the track with
   Recursive Feedback, and choose the plugin in the box below.
2. Press the round MIDI button. Everything you can map gets a frame. For a loop's controls, click the loop first. Pins and
   outputs can be mapped too.
3. Click a control, then move a knob or hit a pad. Its number appears on the control.
4. Press the MIDI button again when you are done.

A knob sets the control. A pad switches it on and off, takes the next step, or presses it. The mapping is kept with the settings.
**save file** and **load file** carry it to another set or to the browser version: all use the same files. In Live you can
also use Live's own **MIDI** button after **Configure**.

## Compared with the Wingie2

With two loops, and **cross** and **restless** at zero, the loops give exactly the same samples as the firmware's code at 44.1 kHz. At other rates the plugin
converts to 44.1 kHz and back. It reports its delay (3 to 6 ms, with the limiter on the outputs) so Live lines it up. The Wingie2's own
microphones, preamp and converters are not modelled.

## Try ideas in the browser first

`prototype/recursive-feedback.html` is the same sound engine and screen as one web page. Open it in Chrome; nothing
to install. **copy settings** there and **paste settings** in the app or plugin carry a sound over, and back. After changing `source/Engine.h` or `apps/dld/recursive.h`, run `prototype/build.sh` and reload.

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
a commercial JUCE licence.
