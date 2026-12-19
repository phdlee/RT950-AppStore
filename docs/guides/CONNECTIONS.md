# Connections

## CW key or paddle

Without any wiring: in CW mode **PTT is a straight key**, and the side keys are a paddle (**PF1 = dit, PF2 = dah**).

An external key uses the **two-plug jack at the side, the one of the programming cable**. Its two serial lines become the key:

| line | as the PC cable | as the key |
|---|---|---|
| RX of the radio | the line the PC **sends** on (TXD of the USB adapter) | **dit** |
| TX of the radio | the line the PC **receives** on (RXD of the USB adapter) | **dah** |
| ground | GND | common |

* A contact closes its line **to ground**. The radio pulls the lines up itself (3.3 V). Put **no voltage** on them: an electronic keyer needs an
  open collector output or a relay.
* A straight key goes between one line and ground. With *Morse Key Type = Auto* a line that is already grounded (mono plug) when CW starts
  means "straight key on the other line". Or set *Straight* / *Paddle* yourself.
* Which contact of the plugs carries which line: find it with a continuity tester on a **3.3 V programming cable** (its TXD = dit, RXD = dah,
  GND = common). We have not yet measured a plug ourselves, so no tip / ring drawing is given here. If dit and dah come out swapped, swap
  the two wires.

Settings, Setup > CW & Digital > CW:

| setting | use |
|---|---|
| Paddle | **Side + Jack** or **Jack only** switches the jack on; *Side keys* leaves the cable to the PC |
| CW Output | **TX** sends, *Practice* only makes the tone |
| TX Ready | *Instant* / *Arm 1st*: on the main screen PTT then switches the jack between key and PC cable instead of keying |
| Iambic Mode, CW Speed, CW Tone, CW Delay, Key Debounce | as on any keyer |

While the jack is the key (the key sign at the top is **blue**) the cable cannot talk to the PC: CAT and the Manager wait.

## Bluetooth

The module in the radio is slow: it passes a few hundred bytes a second (the cable: about 11 000). So:

| task | Bluetooth | cable |
|---|---|---|
| frequency, mode, PTT from the phone: the app [CEC Remote](https://github.com/phdlee/RT950-CECRemote) | yes | - |
| CAT (FT-817 commands) | yes, at 9600 | yes |
| CEC RT-950 Manager: settings, channels, small files | only if your computer offers the radio as a **serial (COM) port**; slow | yes |
| CEC RT-950 Manager: apps, maps, voice, backup | not practical: many minutes to hours | yes |
| **firmware update** | **no**: the radio's boot loader listens on the cable only | yes |

If the radio pairs but no serial port appears, use the cable for the Manager. That is the normal case with modules of the low energy kind.

## The serial port at the side, for your own hardware

* The contacts are those of the programming cable, 3.3 V logic, 8 data bits, no parity, 1 stop bit. The normal speed is 115200 (Setup: CAT speed).
* An app may take the port with the module `uart` of the SDK (`"perms": ["uart"]`): 1200 to 921600 baud, its own buffers for both
  directions (without them: 1 KB for receiving, sending waits). Port numbers: the cable and the Bluetooth module.
* While the app has the port, CAT and the Manager on it pause; they return when the app ends. With version 2 of the module the app can
  hand single CAT commands to the Dock itself.
* The Bluetooth module is the slave side; its radio protocol cannot be changed by an app: to the app it is a serial port at 9600 baud.

Details: [Dock SDK](https://github.com/phdlee/RT950-DockSDK), `docs/API_REFERENCE.md`, section `uart`.
