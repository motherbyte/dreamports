# The original's assembler made short loops longer

About: Switching on and the logos; 00327130; 00327908; 00328FA0

Proof: #2800

In 0x00327130, 0x00327908 and 0x00328FA0 of SLUS_205.73 the shortest loops are seven instructions long, filled up with `nop`. The GNU assembler `match` runs fills up the loop of 0x00328FA0 the same way, and leaves the other two as they are, as each has a second way out in its middle. With those left out, the twins of both come out as the original's bytes with SN Systems' 2.95.2-273a at `-O2 -G0`. `twin` proves such a function where calls take every way through it, as it does 0x00327908. Where the code itself rules one out, as in 0x00327130, whose branch at 0x003271DC is never taken, the same number of `nop`s under `#ifdef MATCHING`, in an `asm` that takes and gives back what the loop compares, leaves the rest of the function as it was.
