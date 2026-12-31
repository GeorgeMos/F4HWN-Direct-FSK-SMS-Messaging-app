# F4HWN-Direct-FSK-SMS-Messaging-app
This app allows messaging to fsk compatible radios. (Other K6's or the uv-32)

For the Quansheng UV-K6 / UV-K5 V3 / UV-K1.

An app for the [F4HWN Fusion firmware](https://github.com/armel/uv-k1-k5v3-firmware-custom), v8.0.0.

Text messages between this radio and a Baofeng UV-32 running
[WaveX](https://github.com/uv32-wavex/wavex-uv32) (its TEXT app), or between two
radios running this app, on the current VFO. Up to 50 characters, with delivery
receipts. Needs firmware API level 5 (v8.0.0).

Both radios: same frequency, FM, same bandwidth, no repeater offset. Messages
arrive only while the app is open. CTCSS/DCS is not sent under the data.

| Key | |
|---|---|
| `0`-`9` | type, as on a phone keypad (`1`: punctuation, `0`: space) |
| `MENU` | send; repeated up to 8 times until the other radio confirms it |
| `F` | delete a letter |
| `*` | send PING (with nothing typed) |
| `UP` / `DOWN` | older / newer messages |
| `EXIT` | cancel the sending, else clear the text, else leave. Keys are not read during a transmission: hold it |

`DELIVERED`: confirmed by the other radio. `NO REPLY`: not confirmed; the text
stays, `MENU` tries again. `RX ONLY`: the radio may not transmit here, or the
channel has an offset. Messages received and delivered are kept in the app's log
(8 KiB, the oldest dropped first) until the app is installed again.

Messages are neither encrypted nor addressed: every radio on the frequency can
read them, and any radio running the app or WaveX's TEXT confirms them.

## Build and install

With Docker running:

```bash
./build.sh
```

Then install `build/SMS.app` from the Apps section of
[UV Studio](https://armel.github.io/uvstudio/). On the radio: `F` then `7`, SMS.

`sdk/` holds unmodified files of the firmware (v8.0.0, commit 2612fe93): the app
interface, the packer and the serial installer. Update them from its `App/apps/`
when a new firmware changes the app interface, and build again.

## Format

The BK4829's FSK modem at 450 baud, sync `30 72 57 6C`, deviation word 1300; the
32-byte packet is described in `sms_app.c`. This is an independent
implementation: no WaveX code (GPL-3.0) is in this repository.

`./test/interop.sh <wavex-uv32>/src/main.c` runs the app against WaveX's own code,
taken from its source tree, on a simulated channel (lost packets, inverted FSK,
busy channel).

## License

GPL-3.0 (`LICENSE`). The files in `sdk/` and the `Dockerfile` come from the
F4HWN firmware and stay under the Apache License 2.0 (`sdk/LICENSE`, `NOTICE`).
