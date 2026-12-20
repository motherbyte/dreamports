# A struct inside a struct is rounded up to four bytes by the original's compiler, and not by a Dreamport's.

About: struct layout; match; twin

Proof: #1883

agbcc gives every struct a size that is a multiple of four bytes, whatever is in it. A struct of five 16-bit values is 12 bytes there, and 10 when clang builds the same C for a Dreamport. So when such a struct sits inside another one, every field after it is two bytes earlier in the Dreamport's build than in the original's memory, while `match` still finds the same bytes, as it builds with agbcc.

Sonic Advance's Egg Hammer Tank showed it. Its arm's segments keep how they are turned in such a struct at 0x30, and where they are at 0x3C and 0x3E. `match` found the tasks the same, and `twin` found the thrown segment one sprite short: at 0x030011B0 the twin left 0x0C and the original 0x0D, as the twin read its place two bytes early and drew it off the screen. A 16-bit field written out at the struct's end, at 0x0A, makes it 12 bytes for both compilers, and `twin` then found the same memory over 2,000 calls.
