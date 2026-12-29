# One function with floats and a small value doesn't come out the same at -G0 or at -G8

About: Switching on and the logos; 00154ED8; 002075F0; 00207F70; 001F1658

Proof: #2918

0x00154ED8 of SLUS_205.73 keeps one value by its distance from `$gp`, as the note on small values says, and sets twelve floats, each made in the code. With SN Systems' 2.95.2-273a at `-O2 -G8` the GNU assembler `match` runs puts those floats in a section of their own, which `match` can't place. At `-O2 -G0`, with the value in `.sdata`, it's reached in full instead, and each zero is stored as a word, not from a float register as the original does. So `twin` proves it, from plain C.

0x002075F0 and 0x00207F70 add letters to a text. Written plainly, both come out as the original's but for one empty instruction in the shortest loop, as in the note on short loops, and what it moves. An `asm` of a `nop` in that loop changed its registers in each of two shapes tried, so `twin` proves both.

0x001F1658 makes a float a double, and is the original's bytes with Sony's 2.9-ee-991111-01 at `-O2 -G0`, as the functions before it are.
