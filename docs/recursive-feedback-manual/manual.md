Recursive Feedback is 2 to 8 feedback loops that listen to one input and can change each other. It is a playable version of Jaap Vink’s studio patch. This manual covers version 3.0, as a Mac app and as a plugin (VST3 and Audio Unit).

## First sound

### In the app

1. Install it (page {{p:Install}}) and open **Recursive Feedback**. macOS asks for the microphone. Say yes if you want to use an audio input.
2. Press play, the triangle at the lower left. A 12-second test sound of five plucked notes and a noise burst starts repeating into the loops.
3. Drag the middle fader (loop gain) up. The echoes last longer, and near the top they keep going by themselves.
4. Turn the left knob (cross) up. The loops start to act on each other.
5. Turn the middle knob (character) slowly from left to right. The effect goes from slow swelling to a rough, fast tangle.
6. Press **?** to see the names of everything. Press it again to hide them.

### In Ableton Live

1. Drag **Recursive Feedback** from **Plug-Ins > VST3 > kailuenliang** onto a track that has sound on it.
2. Play the track, then follow steps 3 to 6 above. There is no play button here: the loops run as long as Live’s audio is on.

Start with your speakers or headphones low. A limiter keeps the output below digital full scale, but a loop at high gain is loud and steady.

## Install

You need a Mac with macOS 11 or later, Apple Silicon or Intel. The plugin is made for Ableton Live 11 or 12.

1. Sign in to GitHub and open the [list of builds](https://github.com/kailuenliang/dual-looper-euclid-seq-wingie2/actions/workflows/recursive-feedback.yml). Click the newest one with a green check, then **Recursive-Feedback-macOS.zip** at the bottom of its page.
2. Double-click the zip in Downloads. You get a folder called **Recursive Feedback**.
3. Quit Live. Open Terminal, type `bash ` with a space after it, drag `install.sh` from that folder into the window, and press Return.
4. In Live, open **Settings > Plug-Ins** and switch on **Use VST3 Plug-In System Folders**. If the plugin is not in the browser, switch it off and on again.

| What | Where it goes |
| --- | --- |
| App | Applications, in your home folder (not the main one) |
| VST3 | Library/Audio/Plug-Ins/VST3, in your home folder |
| Audio Unit | Library/Audio/Plug-Ins/Components, in your home folder |

In Live, use the VST3 or the Audio Unit, not both. To uninstall, delete those three.

The app is not notarised by Apple. If macOS says it cannot check it, run `install.sh`, which clears the "downloaded" mark, or allow it in **System Settings > Privacy & Security**.

## What happens inside one loop

Every loop is the same chain, and its end is connected back to its start. Each trip through the chain changes the sound a little more.

1. **Input.** The incoming sound is scaled by *input feed* and added to what is already coming back.
2. **Delay.** The sound is stored and comes out again after the loop’s delay time, between 1/8 beat and 8 beats.
3. **Ring modulator.** The sound is multiplied by a sine wave, the *carrier*. This replaces its pitches with sums and differences: a 300 Hz tone and a 200 Hz carrier give 100 Hz and 500 Hz. Every trip does it again, so a simple note turns into a cloud.
4. **Reverb.** Smears the sound in time. It also adds a tiny noise, about 70 dB below full scale, so a loop at high gain can start from silence.
5. **Filter.** Off at first. When you pick an overtone, only sound near that pitch keeps going round.
6. **Loop gain and compressor.** The gain sets how much survives the trip. The compressor turns it down as the loop gets louder, so it settles instead of screaming.
7. **Back to the start.** What is left goes to the output and into the delay again, with a little treble removed, as on tape.

**The loop also retunes itself.** When its level rises more than 20 % above its average of the last second or two, the carrier jumps to a random pitch up to an octave above or below its key. This is why a loop left alone keeps changing.

The loops run at 22.05 kHz, so nothing above 11 kHz goes round. The dry sound is not affected. Each loop is mono.

## The screen

The numbers in the picture are used in the rest of this manual. The row at the bottom, 13 to 24 and 30, only shows while a loop is open.

{{screen}}

| Number | What it is |
| --- | --- |
| 1 | A loop. Click it to open its controls, click again to close them |
| 2 | The pin board: which loop changes which |
| 3 | The kinds of pin |
| 4 | Ready-made patterns: ring, pairs, all, own |
| 5, 6 | Knobs: cross, character |
| 7, 8, 9 | Faders: mix, loop gain, input feed |
| 10 | Play / stop (app only) |
| 11 | How many loops, 2 to 8 |
| 12 | Show or hide the words |
| 13 to 24 | The open loop’s own controls |
| 25 | Clear pins: pulls out every pin; press again to put them back |
| 26 | Clear loops: empties the sound in every loop, settings stay |
| 27 | MIDI mapping |
| 28 | The Blippoo. Click it to open its controls, click again to close them |
| 29 | Knob: restless |
| 30 | Tape or fade, for every loop’s delay time |
| 31 | Outputs: turns the pin board into the output board |

### The words

Press **?** (12). Every control gets its name and value, and more settings appear below a line at the bottom. While the words are on, rest the mouse on a control for a hint.

![The same screen with the words on and loop 2 open](images/words.png)

### Reading a loop

- **Each wavy square is one trip through the delay.** The newest is in the middle. As a new trip starts, the older ones move outward.
- **A trip is drawn clockwise from the top left.** Where the line swings wide and bright, the loop was loud. Where it is flat and faint, it was quiet.
- **The small square in the middle** is filled when the loop is on and empty when it is off. With the words on, it is replaced by the loop’s number.
- **A thick outer frame** means the loop is open, or that you are pointing at a pin hole that connects it.

Without words, loops are counted in reading order: left to right, then the next row.

### Stop and start

In the app, stop (10) freezes everything, including the sound inside the loops. Play carries on from the same moment. The app keeps every setting when you quit, and Live saves them with the set. The sound inside the loops is not kept.

## Controls shared by all loops

Double-click any knob or fader to put it back to its starting value. Drag the knobs up and down, or hold Cmd and drag slowly for small steps.

| Control | What it does | Starts at |
| --- | --- | --- |
| Mix (7) | The dry input against the loops. The dry input is only on outputs 1 + 2. In the middle both are at full level. Below the middle the loops fade; above it the dry sound fades. At the top you hear only the loops | 50 % |
| Loop gain (8) | How much comes back on each trip, from x0 to x3.5 | 60 % (x2.1) |
| Input feed (9) | How much of the input goes into the loops, from none to 1.5 times. The dry sound stays the same | 82 % (level x1) |
| Loops (11) | A loop you add starts empty. A loop you remove fades out in under half a second | 4 |
| Cross (5) | How strongly the pins act. At zero, no loop affects another | 40 % |
| Character (6) | What the plain *auto* pins do, from slow swelling to audio-speed modulation. It also changes the *pitch* pins | 30 % |
| Restless (29) | How soon settled loops move on, and how far they steer each other (below) | 40 % |

### What Restless does

At zero the loops stay as you set them. Turned up, two things happen. Neither needs pins, and neither changes your settings: turn the knob back to zero and the loops glide back.

- **Settled loops move on.** Each loop listens to its own level. When it has stayed steady for a while, it takes a new carrier pitch and drifts to a new delay time over a few seconds. That is about 20 to 35 seconds of calm at 40 %, and 6 to 13 at the top. The delay time stays between half and one and a half times yours, and closer to it below 50 %. Now and then it comes home.
- **Loops steer each other.** Every loop’s ring mod and reverb rise and fall slowly around your settings, from about half a minute to a few minutes for one round. They move faster while the next loop swells.

A loop that is sinking also gets slightly more gain, and a loud one slightly less.

### Where loop gain starts to hold

With ring mod at 50 %, a loop dies away or becomes very faint below about 50 % gain. From about 60 % it keeps going by itself. With ring mod at zero, it already holds from about 40 %. These figures come from a test with the starting settings, a half-second tone and 40 seconds of listening.

The gain can go above x1 because the ring modulator and filter take level away, and the compressor holds the rest down.

### What Character does to an auto pin

The four effects overlap, so turning the knob is a slow cross-fade:

| Effect on the receiver | Character 0 % | 25 % | 50 % | 75 % | 100 % |
| --- | --- | --- | --- | --- | --- |
| Pushed down in level | full | 80 % | 40 % | none | none |
| Slow pitch drift | full | 75 % | 50 % | 25 % | none |
| Fast pitch modulation (FM) | none | none | 38 % | 63 % | 50 % |
| Sender’s sound as carrier | none | none | 15 % | 58 % | full |

## One loop’s own controls

Click a loop to see these. Each loop has its own set.

| Control | What it does |
| --- | --- |
| Carrier (13) | The key of the ring modulator’s sine wave: 12 cells, C to B. The shaded cells are the black keys. The change glides in a few hundredths of a second |
| Octave (14) | Moves the carrier one octave down or up. The middle cell with key C is 262 Hz |
| Filter overtone (15) | First cell: filter open, no effect. Cells 1 to 12: a narrow filter on that overtone of the key. Overtone 3 of C at 262 Hz is 785 Hz. The highest it goes is 8.8 kHz |
| Glide (16) | How long the filter takes to travel to a new overtone: 2, 20 or 60 seconds |
| Delay (17) | Time for one trip, 1/8 beat to 8 beats, in steps of 1/8 beat. At most 11.9 seconds, however slow the tempo. Changing it bends the pitch like tape, unless fade (30) is on |
| Tape / fade (30) | One switch for all loops. Tape: a new delay time slides in and the pitch bends. Fade: the loop crosses over to the new time in 0.06 seconds and keeps its pitch. This also covers tempo changes, the moves Restless makes, and time pins, which then shimmer slightly instead of bending |
| Ring mod (18) | 0 %: a plain echo. 50 %: half echo, half ring modulated. 100 %: fully ring modulated on every trip |
| Reverb (19) | How much the sound is smeared on each trip. More also means longer smears |
| Compressor (20) | Light, medium, hard, max: how firmly the loop is held down as it gets loud |
| Loop (21) | On / off. Off mutes this loop almost at once, and what was in it is wiped as the delay runs on |
| Input (22) | On / off. Off: nothing new comes in from outside and the loop plays on by itself. A *feed* pin still gets in |
| Retune (23) | Moves the carrier to a random pitch, up to an octave above or below its key |
| Clear (24) | Empties the delay and reverb. The carrier keeps its pitch |

### Two things that surprise people

- **The carrier is rarely exactly on its key.** Every retune adds a random distance to the key, and it stays until the next retune. Picking another key moves the carrier by the right interval, but the random distance remains. With the words on, the line under the controls shows the real carrier in Hz.
- **The filter follows the key, not the retuned carrier.** So the overtone you picked stays still while the ring modulator wanders around it.

### How far the compressor turns down

The table shows the reduction when the loop’s level is at half of full scale.

| Setting | Reduction |
| --- | --- |
| Light | 3.5 dB |
| Medium | 8 dB |
| Hard | 13 dB |
| Max | 19 dB |

It reacts to a rise in about a thousandth of a second and lets go over about 0.15 seconds.

### Starting settings

The loops start with different delays and keys so that they grow apart. All start with ring mod 50 %, reverb 60 %, medium compressor and the filter open.

| Loop | Delay in beats | Carrier |
| --- | --- | --- |
| 1 | 1 | C4 |
| 2 | 1 | C4 |
| 3 | 3/4 | G4 |
| 4 | 1 1/4 | C3 |
| 5 | 7/8 | E4 |
| 6 | 1 1/2 | G3 |
| 7 | 5/8 | C5 |
| 8 | 1 3/4 | D4 |

## The pin board

A pin in a hole means: the loop of this row changes the loop of this column. Row 1, column 2 is loop 1 acting on loop 2. The dots on the diagonal are a loop meeting itself, and take no pin.

### Handling pins

- **Choose a kind** in the strip below the board (3).
- **Push a pin in:** click an empty hole. Keep the button down and drag to fill more holes.
- **Pull a pin out:** choose its kind, then click it.
- **Change its strength:** choose its kind, then drag the pin up or down. It runs from 10 % to 100 %, and a bigger pin is stronger. With the words on, the value shows above the board.
- **Swap a pin:** choose another kind and click the pin. The new one starts at 100 %.
- **Point at a hole** to light up its row, its column and the two loops.
- **Pull them all:** press the × beside the board (25). Press it again on the empty board to put them back.

### The kinds of pin

| Pin | What the sender does to the receiver |
| --- | --- |
| Auto (plain) | Whatever the Character knob says |
| Tone (wave) | The sender’s sound replaces the sine wave in the receiver’s ring modulator. The receiver’s ring mod must be up, or nothing happens |
| Pitch (zigzag) | Moves the receiver’s carrier. Character low: a slow drift of up to 7 semitones as the sender swells and fades. Character high: fast vibrato at audio speed, which is FM. The receiver’s ring mod must be up |
| Level (wedge) | While the sender swells, the receiver is pushed down, by up to 92 %. If the sender stays loud, it loses its grip over about 6 seconds and the receiver comes back |
| Time (four lines) | The sender’s swells stretch and shorten the receiver’s delay by up to 8 %, which bends its pitch like tape |
| Feed (arrow) | The sender’s sound goes into the receiver’s delay, at up to 60 % of its level |

Those limits are for Cross at 100 %, a pin at 100 %, and one pin in the column.

### How strong a pin really is

<p class="formula">effect = cross × pin strength ÷ √(number of pins in the column)</p>

Several pins in one column share their strength, so connecting everything to everything does not simply silence the loops. With four full pins in a column, each acts at half strength.

### Ready-made patterns

| Pattern (4) | Pins |
| --- | --- |
| Ring | Each loop acts on the next one, and the last acts on the first |
| Pairs | 1 and 2 act on each other, then 3 and 4, 5 and 6, 7 and 8 |
| All | Every loop acts on every other |
| Own (pencil) | The pins you placed yourself |

The first three use plain auto pins and adapt when you add loops. As soon as you change a pin on one of them, the pattern is copied to *own* and replaces what was there. If you want to keep your own pins, use **copy settings** first.

## The Blippoo

The box with sixteen dots (28) is a second instrument beside the loops, after Rob Hordijk’s Blippoo Box. Two oscillators clock each other’s shift registers. Each register holds eight bits, and its last three bits make a stepped voltage that bends both oscillators. That is the rungler. The sixteen dots are the bits. Opening the box the first time switches it on.

![The Blippoo open, with its row and column b on the pin board and its scale at the lower right](images/blippoo.png)

| Control | What it does |
| --- | --- |
| rate 1, rate 2 | Speed of the two oscillators, 0.1 Hz to 5 kHz. Slow gives single clicks, fast gives buzz and tone |
| chaos | How far the runglers bend the oscillators, the click pitches and the filter. At 0 they run evenly |
| lock | The chance that an old bit goes round again instead of a new one. At 0 it never settles, in the middle a phrase repeats and slowly changes, at the top the last eight steps repeat |
| body | Dry clicks on the left, ringing clicks next, and from about the middle the Blippoo’s own twin filter fades in |
| pitch | How high the clicks and the filter sit |
| gate | The low pass gate: off, then from short plucks to long notes (below) |
| pins | How much the rungler moves your pins (below) |
| level | Loudness of the Blippoo |
| root | The home note of the scale, C to B, in tune with the loops’ carriers |
| output | The row of holes at the right: the mix, one output, or a pair. It works like the output board (page {{p:Where each loop comes out}}) |
| on | Switches it on or off |
| scale | The box of lines beside the on button. Each line is a note in one octave, and the thick ones are the root. Click it for the list |

### The low pass gate

This is a simple take on the Buchla 292. With the gate up, each click also strikes a tone, and everything goes through a gate that gets quieter and darker together. Harder clicks open it further, so they are louder and brighter. Turning gate up makes the notes last longer. There are two gates, one per oscillator, leaning left and right. Body adds overtones to the tone, and past the middle it sends the twin filter through the gates too.

### Scales

With a scale chosen, every click, tone and filter peak lands on the nearest note of it. Chaos then sets how far the melody leaps, and pitch sets its register. The scale does not change the loops.

| Scale | Steps above the root |
| --- | --- |
| free | Any pitch |
| major, minor, major pentatonic, minor pentatonic | The usual ones, equal tempered |
| just major | 1, 9/8, 5/4, 4/3, 3/2, 5/3, 15/8 |
| just minor | 1, 9/8, 6/5, 4/3, 3/2, 8/5, 9/5 |
| harmonic series | Harmonics 8 to 15: 1, 9/8, 5/4, 11/8, 3/2, 13/8, 7/4, 15/8 |
| gong | 1, 9/8, 81/64, 3/2, 27/16 |
| shang | 1, 9/8, 4/3, 3/2, 16/9 |
| jue | 1, 32/27, 4/3, 128/81, 16/9 |
| zhi | 1, 9/8, 4/3, 3/2, 27/16 |
| yu | 1, 32/27, 4/3, 3/2, 16/9 |
| guqin, just | 1, 9/8, 5/4, 3/2, 5/3 |
| twelve lü | All twelve notes from the same chain of pure fifths |

Gong, shang, jue, zhi and yu are the five modes of one pentatonic scale. It is tuned by sanfen sunyi, the old Chinese method of stacking pure fifths. The guqin tuning uses purer thirds and sixths. [John Thompson’s qin tuning page](https://silkqin.com/08anal/tunings.htm) compares the two.

### Its pins

With the Blippoo on, the board gets one more row and column, marked b. These pins work without the cross knob.

| Pin | Row b: Blippoo into a loop | Column b: a loop into the Blippoo |
| --- | --- | --- |
| auto | Same as feed | Same as tone |
| tone | Modulates the loop’s sound | The loop’s sound helps decide each new bit |
| pitch | Moves the loop’s pitch | A louder loop raises the pitch |
| level | Turns the loop down | A louder loop quietens the Blippoo |
| time | Moves the loop’s delay time | A louder loop speeds it up |
| feed | Its clicks go into the loop | The loop’s sound goes through its filter, so turn body up |

Clicks sent into a loop soon blur into a drone. To keep them apart, bring the loop gain and that loop’s reverb down.

### The rungler moves the pins

The pins knob moves the pins between loops, so cross must be up to hear it. At 0 they stay put. Towards the middle the bits pull pins out and push them back in. Past the middle they also travel to other loops in the same row. The board shows where the pins are now, and a dashed ring marks where you put one. Your own pattern is never lost: turn the knob back to 0. With lock at the top the movement repeats.

## Where each loop comes out

Each loop, and the Blippoo, can go to its own output. Press the small arrow button to the right of the pin board (31). The board then shows outputs instead of pins. Press it again to go back. The pins keep working while you look at the outputs.

![The output board. Loop 1 is on output 1, loop 2 on output 2, loop 3 on 3 + 4, loop 4 in the mix, and the Blippoo on 7 + 8](images/outputs.png)

Rows are the sources: the loops, and **b** for the Blippoo when it is on. Columns are the outputs.

| Hole | Where the sound goes |
| --- | --- |
| First column, **mix** | The stereo mix on outputs 1 + 2, with the loops spread from left to right |
| **1**, **2**, **3** and up | That one output |
| Both holes of a pair, such as 3 and 4 | Both outputs |
| No pin | Silent, but still connected to the other loops |

- **Send a loop somewhere:** click a hole in its row. The pin moves there.
- **Use a pair:** click the second hole of the pair as well.
- **Take a pin out:** click it again.

Three buttons below the board set every row at once:

| Button | What it does |
| --- | --- |
| mix | Everything goes to the stereo mix |
| one each | Loop 1 on output 1, loop 2 on output 2, and so on |
| pair each | Loop 1 on 1 + 2, loop 2 on 3 + 4, and so on |

With *one each* and *pair each*, the Blippoo gets the next free pair. If there is none, it goes to the mix.

### Mono and stereo

- **A loop is mono.** On a pair, the same sound comes out of both sides, so it sits in the middle.
- **The Blippoo is stereo** in the mix and on a pair. On one output, its two sides are added together.
- **For two loops left and right,** put one on 3 and the other on 4.

### Good to know

- A dashed ring means that output is not there: the audio card has fewer outputs, or no track in Live listens to it yet. The loop stays in the mix until it is there.
- The dry input is only on outputs 1 + 2.
- Loops can share an output. A limiter on every pair keeps the sum from clipping.
- Outputs can be automated and mapped to MIDI.

## The app: sound in, out and recording

Press **?** to see these. They sit below the line at the bottom. Play, recording, sound in and sound out are also in the **Sound** menu.

| Control | What it does |
| --- | --- |
| sound in | The test sound, an audio file, the audio input, or nothing. Files repeat. You can also drop a file on the window |
| sound out | Opens a window to choose the audio card, its outputs and inputs, and MIDI. Up to 16 outputs. Switch on every pair you need |
| record | Press to start, press again to stop. It saves a 24-bit WAV in Music > Recursive Feedback, with a channel for each output in use |
| tempo | 20 to 300 beats per minute. Delay times are counted in these beats |

**Eight speakers:** choose the 8-output card under *sound out*, set 8 loops (11), press the arrow button (31), then *one each*. To give the Blippoo a pair of its own, use six loops.

With a microphone, use headphones. Otherwise it hears the speakers and makes a second feedback loop through the room.

### Settings in both the app and the plugin

| Control | What it does |
| --- | --- |
| stereo in / mono in | Mono: every loop gets left and right mixed together. Stereo: odd loops get the left side, even loops the right |
| notes | MIDI notes set the carriers. *all loops*: every note sets every loop. *channel = loop*: MIDI channel 1 plays loop 1, channel 2 loop 2, and so on |
| inputs off / inputs on | Closes or opens the input of all eight loops at once |
| copy settings | Puts every setting on the clipboard as text, so you can keep or share it |
| paste settings | Loads such a text. The app, the plugin and the browser version read each other’s |
| start over | Puts every setting back. Your own pins are removed |

### Under the hood

These six sliders set how strong the pins can get. Double-click one to put it back.

| Slider | What it changes | Range | Starts at |
| --- | --- | --- | --- |
| Level push | How far a swell pushes the receiver down | 0 to 1 | 0.92 |
| Slow drift | Slow pitch drift, in semitones. The drift never goes past 12 | 0 to 24 | 7 |
| Fast FM | Depth of the fast pitch modulation | 0 to 8 | 2 |
| Time bend | How far a time pin bends the delay, as a share of it. 0.08 is 8 % | 0 to 0.2 | 0.08 |
| Cross feed | How loud a feed pin is | 0 to 1.5 | 0.6 |
| Grip | Seconds until a loop that stays loud lets the others come back | 0.5 to 20 | 6 |

## The plugin in Ableton Live

Put it on an audio track, on a return track, or after an instrument. On a return track, set mix (7) to the top, so only the loops come back.

**Tempo.** With *tempo* on **Live**, delay times follow the set. With *own*, they use the tempo slider.

### Each loop on its own track

Every Out of the plugin is a stereo pair:

| On the output board | In Live |
| --- | --- |
| mix, 1 + 2 | The plugin’s own track |
| 3 + 4 | Out 2 |
| 5 + 6 | Out 3 |
| 7 + 8, up to 15 + 16 | Out 4, up to Out 8 |

1. In the plugin, press the arrow button (31), then **pair each**. Loop 1 stays on the plugin’s own track, loop 2 goes to Out 2, loop 3 to Out 3, and so on.
2. In Live, make an audio track. Set the upper **Audio From** box to the plugin’s track and the lower box to **Out 2**.
3. Set **Monitor** to **In**. Loop 2 now comes out of this track. Add effects or record it.
4. To send it to its own speakers, set **Audio To** to **Ext. Out** and pick the pair. Switch that pair on first in **Settings > Audio > Output Config**.
5. Do the same for Out 3 and up.

A loop on output 3 alone is heard only on the left of Out 2, because 3 is the left side of the pair. Use both holes to hear it in the middle.

**Not confirmed yet:** Ableton describes these steps for instruments. Whether Live also lists the extra outputs of an audio effect has not been tested. If Out 2 is missing, keep the loops in the mix, or use the app for separate outputs.

### Automation

Every control can be automated. The plugin has more controls than Live shows by itself, so Live’s device panel starts empty. Open it with the small triangle, press **Configure**, and click the controls you want in the plugin’s window.

### Playing the carriers with notes

Add a MIDI track, set **MIDI To** to the track with Recursive Feedback, and choose the plugin in the box below. MIDI note 60 (C3 in Live) is the middle octave. In the app, a connected keyboard plays the carriers directly.

## Mapping a MIDI controller

![Mapping: everything you can map has a dashed frame, and mapped controls show their number](images/midi.png)

1. In Live only: add a MIDI track, set **MIDI From** to your controller and **Monitor** to **In**. Set **MIDI To** to the track with Recursive Feedback, and choose the plugin in the box below. In the app, a controller works as soon as it is plugged in.
2. Press the MIDI button (27). For a loop’s own controls, click the loop first.
3. Click a control, a pin or an output, then move a knob or hit a pad. Its number appears on the control.
4. Repeat for the others, then press the MIDI button again.

A knob sets the control. A pad switches it on and off, takes the next step, or presses it.

While mapping, *remove* takes the mapping off the chosen control and *remove all* clears everything. *save file* writes the mapping to a file and *load file* reads one. The mapping is also kept with your settings.

## Things to try

- **Hear what cross and character do.** Use 2 loops and the ring pattern. Set cross to 70 %, then turn character slowly from left to right.
- **Loops that take turns.** Use 4 loops, ring, cross 80 %, character at zero and loop gain at 70 %. Switch the inputs off once it sounds.
- **A slow drone.** Set loop gain to 70 %, then give each loop a different filter overtone with a 60-second glide. Change one overtone at a time and wait.
- **A sound that travels.** Put feed pins from 1 to 2, 2 to 3 and 3 to 4, pull out all other pins, and set cross to 100 %. Leave only loop 1’s input on. The sound enters loop 1 and moves across.
- **A ring of speakers.** Use the app with an 8-output card, 8 loops, the ring pattern and *one each*. With cross up, the swells pass from speaker to speaker.
- **Metallic noise.** Use the all pattern, character at 100 %, and ring mod at 100 % in every loop.

## If something is wrong

| Problem | Try this |
| --- | --- |
| No sound in the app | Press play. Check *sound out*, and that *sound in* is not set to nothing |
| I only hear the dry sound | Turn up mix, input feed and loop gain. Check that the loops and their inputs are on |
| A loop is silent | Look at its row on the output board. No pin means no output |
| A loop is only on one side | It is on one output of a pair. Click the other hole of the pair too |
| The pins do nothing | Turn cross up. For tone and pitch pins, also turn up ring mod in the receiving loop |
| It dies away | Turn up loop gain, or turn down ring mod |
| It is too loud or harsh | Lower loop gain, choose a harder compressor, or press clear |
| The delay will not get longer | It has reached 11.9 seconds. Use a faster tempo or fewer beats |
| The app does not hear the microphone | Allow it in System Settings > Privacy & Security > Microphone, then choose the input under *sound out* |
| My card’s 8 outputs do not show | Choose the card under *sound out* and switch on all its outputs there |
| `install.sh` says the app is not in this folder | Use the `install.sh` from the unzipped download, not the one in the source code |
| The plugin is not in Live’s browser | Switch **Use VST3 Plug-In System Folders** off and on again |

## The browser version

`plugins/recursive-feedback/prototype/recursive-feedback.html` in the source code is the same instrument as one web page. Open it in Chrome; there is nothing to install. It has no output board. Instead, *outputs* offers the stereo mix or one loop per output, and the Blippoo’s *output* is mix or own. The loops, the pin board and the Blippoo work the same way.

## Credits

The feedback patch follows Jaap Vink’s work at the Institute of Sonology. The Blippoo section follows Rob Hordijk’s Blippoo Box, and its low pass gate the Buchla 292. The loop is the same code as the Recursive Feedback mode of the custom firmware for Meng Qi’s Wingie2. The source is on [GitHub](https://github.com/kailuenliang/dual-looper-euclid-seq-wingie2) under GPLv3.
