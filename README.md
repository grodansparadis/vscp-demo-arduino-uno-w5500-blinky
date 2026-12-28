# Arduino Uno W5500 VSCP Blinky — constrained reference prototype

**Documentation:** <https://docs.vscp.org/>

**Status: prototype, not a fully MDF-compliant VSCP Blinky device.**

## Hardware

- Arduino Uno R3 / ATmega328P, W5500 Ethernet shield, Ethernet library (Arduino Ethernet 2.x).
- LED: onboard D13; momentary button D2 to GND (INPUT_PULLUP).
- W5500 CS D10; shield SPI D11/D12/D13. D13 LED activity can conflict with SPI on some Uno/shield combinations. **For reliable operation move LED_PIN to D7 and use an external LED plus resistor.**
- Set static IP and server address in `src/blinky.ino`.
- Set a globally unique GUID; sample GUID is a placeholder.

## Building

Open `src/blinky.ino` in Arduino IDE, with `src/config.h` in the same sketch directory. For CLI, rename the `src` directory to `blinky` or use `arduino-cli compile --fqbn arduino:avr:uno src` if supported by your CLI layout. Select **Arduino Uno**, install **Ethernet** library.

In `config.h` choose `VSCP_TRANSPORT` as `TRANSPORT_TCP`, `TRANSPORT_UDP`, or `TRANSPORT_MULTICAST`.

## Transport behavior

- UDP: sends to configured server:33333, receives unencrypted format-1 VSCP-GBP datagrams on local UDP port 33333. Maximum accepted event data is 8 bytes.
- Multicast: sends to 224.0.23.158:9598, joins the same group using `EthernetUDP.beginMulticast()`. Confirm this API is supported by the installed Ethernet library/W5500 stack. If not, use a library supporting IGMP multicast membership.
- TCP: opens VSCP TCP/IP Link port 9598, sends USER/PASS/RCVLOOP and SEND text commands. **This is an exploratory adapter:** it does not implement proper greeting/response sequencing, dual connections, reliable command acknowledgements, event data parsing or full server compatibility. It must not be described as validated.

## Blinky behavior

- Incoming class 30 control event type 2 starts blinking; type 3 stops; type 5 sets LED on; type 6 sets LED off.
- Button transitions transmit class 30 type 2 (press) and type 3 (release).
- Every 60 seconds send class 20 type 9 heartbeat, no data.
- No persistent register model, MDF hosting, decision matrix, zones/subzones, complete button event set, Level II register abstraction, bootloader, encrypted UDP, or authentication.
- The class 30 START/STOP choices above are **provisional**, and MUST be reconciled with the actual current Blinky MDF and event definitions before interoperability claims.

## Security

- Unencrypted UDP and multicast have no peer authentication. Restrict to trusted LANs.
- TCP Link credentials are stored in firmware and transmitted without TLS. Do not use real secrets on an untrusted network.
- No replay protection. Do not expose these ports to the Internet.

## Tests

`python3 -m unittest discover -s tests -v`

These tests check GBP frame size, CRC-16/CCITT-FALSE and example event class/type values. They do not test Arduino hardware or real server interoperability.

## Sources

- [VSCP binary framing specification](https://github.com/grodansparadis/vscp-doc-spec/blob/master/vscp_over_binary.md)
- [VSCP UDP specification](https://github.com/grodansparadis/vscp-doc-spec/blob/master/vscp_over_udp.md)
- [VSCP multicast specification](https://github.com/grodansparadis/vscp-doc-spec/blob/master/vscp_over_multicast.md)
- [Blinky documentation](https://github.com/grodansparadis/vscp/wiki/Blinky)
