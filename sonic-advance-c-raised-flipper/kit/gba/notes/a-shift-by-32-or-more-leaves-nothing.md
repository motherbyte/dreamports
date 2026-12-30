# A shift by a register of 32 or more leaves nothing on the console, where C's wraps round in a twin.

About: the processor's shifts; twins and their proof

Proof: #1884

The ARM7's shifts by a register take the register's lowest byte, and `lsl` and `lsr` by 32 or more leave 0, as `asr` of a number with no sign does. C leaves a shift by 32 or more undefined, and the WebAssembly a twin is built to takes the count modulo 32, so `1 << 40` is 256 there. Sonic Advance's `Task_SwingRope`, `0x0808852C`, tests each character on its rope with `asr` of its number by the character's place, in a loop that runs as many times as the act's number of characters at `0x03005088` says. Given 73 there by `twin`, its twin read the rope's bits again from the 33rd character on and left `0xED` where the original left `0xEC`, on call 734 of seed 1. With its shifts written to give 0 from 32 on, the same call left the same memory, and so did 40,000 calls over two seeds.
