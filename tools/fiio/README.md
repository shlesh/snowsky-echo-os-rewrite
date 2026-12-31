# Reading FiiO's firmware

Small scripts used to compare FiiO's V3.0.0 with this firmware. No FiiO code is in here: they read your own copy of
`ECHOV300.IMG`, from the update that FiiO offers for download.

```sh
pip install capstone unicorn
export ECHO_STOCK=~/ECHOV300.IMG
cd tools/fiio
python3 asm.py mods                       # the modules: number, place in the file, address in RAM
python3 asm.py 0 03067ae0 03067b30        # a part of module 0 as assembler
python3 callers.py 305639e                # who calls the function that sets a pin
```

| Script | What it shows |
|---|---|
| `asm.py` | code as assembler; module 99 is the Bluetooth screen, which FiiO's own table does not list |
| `callers.py` | who calls a function |
| `literal.py` | who uses a number or an address |
| `access.py` | who reads or writes an address in RAM |
| `bt_sends.py` | every message to the Bluetooth module |
| `pins_all.py` | every change of a pin |
| `dac_regs.py` | every register written to the sound chips |
| `start_pins.py`, `our_pins.py`, `pins_compare.py` | every pin after FiiO's start and in ours while a song plays, and the difference |

Useful addresses: pin level `0x305639e`, direction `0x3056364`, function `0x30527d4`; message to the Bluetooth module
`0x30675c6`; sound chip register `0x306116c`; settings `0x302234c`, in them `+0x344` = headphones connected; `0x3022324` = the
sound goes to Bluetooth. What was learned with them is in the
[notes on FiiO's firmware](https://github.com/shlesh/snowsky-echo-fw/blob/main/docs/OS-NOTES.md).
