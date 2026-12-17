# Chunky spec (our own summary of the TAPE 2.0 guidebook)

Source: the guidebook Noah shared (Google Doc). This file restates its behaviours in our own words
as the build spec. Hardware-only items (battery, SD, firmware, power switch) are out of scope.
Where the guidebook is inconsistent (it says both "3 banks" and "5 banks A-E") we use **5 banks**.

## Instrument model
- Two sample engines, each with 5 banks (A-E) x 14 slots:
  - **JAMMI**: one sample played chromatically across the keyboard, up to 7 voices.
  - **CUBBI**: one one-shot sample per key on the lower white-key row, up to 7 voices.
- A temporary **Buffer** (15th white key) holds the latest recording until saved to a slot.
  Buffer and looper content are not persistent on the hardware; in the plugin they are kept in project state.
- Boot default ("safe mode"): a built-in sine sample, every control at its default.
- Mode switch: **Record** position (input monitoring on, main key records) vs **Play** position
  (monitoring off, main key becomes Shift).
- Main key: record (momentary; optional latch) in Record mode, Shift in Play mode.
- Audio is 16-bit/48 kHz stereo WAV; slots are named like `jammi_b4.wav`, `cubbi_a12.wav`.

## Per-slot settings (stored with each preset slot)
speed/direction, volume (0-200 %), pan, start, end, attack, decay, loop on/off, key-hold (sustain) on/off.

## Encoders (every knob is an endless push-encoder with pages; press = next page, Shift+press = reset)
| Knob | Page 1 | Page 2 | Page 3 | Shift (while turning) |
|---|---|---|---|---|
| Staging | speed + reverse (speed icon) | sample volume | - | P1: step in 5ths/octaves (or fine-tune, option). P2: pan |
| Start | start point | attack | - | moves start+end together / attack+decay together; Shift+press toggles **loop** |
| End | end point | decay | - | same as Start; Shift+press toggles **key hold** |
| Wand (FX) | delay+reverb amount (blue) | tape saturation/drive/compression | multimode filter LP<-noon->HP | P1: delay time. P2: wow+flutter. P3: resonance. Shift+press resets all 3 FX |
| Transport (big) | looper speed/direction; scrub when paused; press = reset speed | - | - | step in 5ths/octaves |
| Volume | master output gain (LED = VU meter) | input gain (mic/aux) | - | master compressor amount; Shift+press cycles input-monitor routing (3 positions) |

Option: split the wand's delay+reverb into two effects on one knob (noon = off, right = delay, left = reverb).

## Looper (clockless, tape style)
- Loop key: 1st press = record (red), 2nd press = fix length and overdub (yellow); Play/Pause or Loop toggles overdub on/off.
- Play/Pause key: playback control. Hold both for 2 s = erase.
- Record cue: hold Play/Pause + press Loop to arm; recording starts on the first note played.
- Overdub decay: Shift+Play/Pause lowers existing material 10 % per pass (repeatable); Shift+Loop raises back to 100 %.
- Transport knob = varispeed + reverse; manual scrub while paused; stepped pitch with Shift.
- Samples/loops can be copied between sampler and looper. Tape slew when the looper starts/stops (option).

## FX / routing
- Chain: delay+reverb -> tape -> filter. Shift-menu switch: FX **pre-looper** (recorded into loops) or **post-looper**.
- Input select: Mic, Aux, **Re-Sample** (master output back into the sampler). Plugin: track input, sidechain, re-sample.
- Input monitor routing: 1 = dry monitor to headphones only while in Record mode; 2 = wet monitor (through sampler/FX/looper) to both outputs; 3 = aux to headphones always, master as FX send.
- Master compressor sits after looper and FX; then volume.

## Shift menu (on the black keys, hold Shift)
Mode/bank select (JAMMI, CUBBI; cycle banks A-E), input select (mic/aux/re-sample), FX position (pre/post), and
preset management: **Erase**, **Copy**, **Save** (source = Buffer by default; copy can also target the looper).
Bank colours: A purple, B gold, C teal, D dark orange, E lime.

## Options (the hardware's options.json; ours become plugin settings)
record latch, MIDI in channel, MIDI out channel, tape slew on/off, monitor position at start, pitch-quantize behaviour, delay/reverb split.

## MIDI
- In: notes across 4 octaves; notes keep playing while Shift is held; CCs for the core controls.
- Out: 2 octaves of notes from the keyboard, CCs from all knobs/pages.
- Chunky addition (requested): **MIDI learn on every control**, any CC, saved with the project.

## Reference: the open-source firmware (MIT)
The instrument's firmware and hardware files are public (CHOMPI-Club/CHOMPI, MIT licence; artwork, logos and trade dress excluded).
We use it only as a behaviour reference and for the default MIDI map; no artwork is reused and Chunky keeps its own name and look.

Default CC map (`Source/engine/DefaultMidiMap.h`), all re-learnable:
| CC | Control | CC | Control |
|---|---|---|---|
| 20 | Speed | 28 | Sample volume |
| 21 | Start | 29 | Attack |
| 22 | End | 30 | Decay |
| 23 | FX wand (delay+reverb) | 31 | Tape drive |
| 24 | Looper transport speed | 32 | Input gain |
| 25 | Master volume | 33 | Filter |
| 26 | Play/Pause key | 27 | Loop key |

Keys (CC 26/27) read as pressed above about two thirds and released below one third, with a dead zone between.
Control positions on the faceplate were checked against the open blank-panel outline (325 x 105 mm): encoder and LED
centres land within about 1 % of Chunky's layout.
