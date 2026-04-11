# AirFlyMouse UART Protocol Manual

This document describes how an external device must send UART data to the STM32H755 AirFlyMouse firmware so that it is converted into USB keyboard and mouse input on the PC.

## UART settings

- Interface: `UART4`
- Baud rate: `115200`
- Data bits: `8`
- Parity: `None`
- Stop bits: `1`
- Flow control: `None`

This is standard `115200 8N1`.

## Command framing

Every command must be sent as a C-style string:

- Command bytes
- Followed by a terminating `NUL` byte: `0x00`

The terminating `NUL` is required. A newline (`'\n'`, `0x0A`) or carriage return (`'\r'`, `0x0D`) does not finish a command.

Valid example on the wire:

```text
khello<00>
m1,20,-10,0,0<00>
```

`<00>` means one byte with value `0x00`.

Multiple commands may be sent back-to-back:

```text
kHello<00>m1,15,0,0,0<00>k world<00>
```

## Command types

The first character of every command selects the command type:

- `k` = keyboard text
- `m` = mouse report

Only lowercase `k` and `m` are valid.

## Keyboard command

Format:

```text
k<text><00>
```

Example:

```text
kHello world!<00>
```

Behavior:

- The STM32 removes the leading `k`
- The remaining text is typed on the PC as USB keyboard input
- The firmware sends normal key press and key release reports automatically

### Keyboard rules

- Text must not be empty
- Text must be ASCII only: bytes `0x00` to `0x7F`
- Characters must exist in the firmware's US keyboard HID mapping
- If any character is unsupported, the whole command is ignored
- The `NUL` byte `0x00` cannot appear inside the text because it ends the command

Common supported characters:

- Letters: `A-Z`, `a-z`
- Numbers: `0-9`
- Space and common punctuation
- `Tab` (`0x09`)
- `Line Feed` (`0x0A`) -> sent as Enter
- `Carriage Return` (`0x0D`) -> sent as Enter
- `Backspace` (`0x08`)
- `Escape` (`0x1B`)

### Keyboard length limit

- Maximum full command length before the terminating `NUL`: `95` bytes
- Because the first byte is `k`, the maximum keyboard text payload is effectively `94` characters

If this limit is exceeded, the current command is discarded and ignored.

## Mouse command

Format:

```text
m<buttons>,<x>,<y>,<vertical_scroll>,<horizontal_scroll><00>
```

Example:

```text
m1,25,-10,0,0<00>
```

Behavior:

- The STM32 removes the leading `m`
- It parses 5 comma-separated integer fields
- The values are passed directly to `tud_hid_mouse_report()`

### Mouse fields

`buttons`

- Range: `0` to `255`
- Sent as the mouse button bitmask
- Standard HID mouse meaning for the lowest 5 bits:
- Bit 0 = left button
- Bit 1 = right button
- Bit 2 = middle button
- Bit 3 = backward button
- Bit 4 = forward button

`x`

- Range: `-127` to `127`
- Relative horizontal movement

`y`

- Range: `-127` to `127`
- Relative vertical movement

`vertical_scroll`

- Range: `-127` to `127`
- Relative mouse wheel movement

`horizontal_scroll`

- Range: `-127` to `127`
- Relative horizontal wheel movement

### Mouse parser rules

- Exactly 5 numeric fields are required
- Fields must be separated by commas
- Spaces and tabs around numbers are allowed
- `+` and `-` signs are allowed on signed fields
- Extra data after the fifth field makes the command invalid

Valid examples:

```text
m0,0,0,0,0<00>
m1,20,-10,0,0<00>
m 3 , 5 , 5 , 0 , 0 <00>
m0,+10,-10,+1,-1<00>
```

Invalid examples:

```text
m1,20,-10,0<00>
m1,20,-10,0,0,5<00>
m256,0,0,0,0<00>
m1,128,0,0,0<00>
m1;20;0;0;0<00>
```

## Invalid command handling

If a command is invalid, it is ignored.

The firmware does not send:

- ACK
- NACK
- Error message
- Retry request

So the external device must assume silence on failure.

## Overflow behavior

### UART command overflow

If more than `95` bytes are received before the terminating `NUL`:

- The current command is discarded
- Incoming bytes are ignored until the next `NUL` arrives
- After that, the parser is ready for a new command

### UART overrun

If the STM32 UART peripheral overruns:

- The receive data is flushed
- The current partial command is discarded
- Parsing resumes only after the next `NUL`

## Queueing behavior

The firmware has a small internal USB command queue:

- Up to `8` pending commands

If the queue is full:

- New commands are ignored
- No error is reported back over UART

Important:

- A long keyboard text command occupies one queue slot, but it can take longer to finish than a mouse command
- Do not burst a large number of commands without pacing unless command loss is acceptable

## Recommended sender behavior

- Always terminate each command with `0x00`
- Use lowercase `k` and `m`
- Keep commands short
- Do not rely on newline as a terminator
- Validate numeric ranges on the sender side before transmitting
- Avoid sending more than 8 commands in a burst
- If reliable delivery is required, add a higher-level acknowledgement protocol in a future firmware version

## Reference examples

Type text:

```text
kHello<00>
kHello world!<00>
kLine 1\x0DLine 2<00>
```

Mouse movement only:

```text
m0,30,0,0,0<00>
m0,-30,15,0,0<00>
```

Mouse click with movement:

```text
m1,5,0,0,0<00>
```

Scroll:

```text
m0,0,0,1,0<00>
m0,0,0,-1,0<00>
m0,0,0,0,1<00>
```

## Summary

- Transport: `UART4`, `115200 8N1`
- Each command must end with `0x00`
- `k...<00>` types keyboard text
- `mbuttons,x,y,vscroll,hscroll<00>` sends a mouse report
- Invalid commands are silently ignored
- There is no acknowledgement from the STM32
