# A call's answer copied through another register comes from a change of its type

About: Switching on and the logos; 002E7A60; 002CE990; 002D66C0

Proof: #2902

0x002E7A60 of SLUS_205.73 is in a part built with nothing optimised, and copies what it's given back into another register before it gives it back itself. With SN Systems' 2.95.2-273a at `-O0 -G0` a plain `return` of the call leaves both copies out, a variable is kept on the stack, and a `register` one takes a register that has to be saved. Taking the answer through a 64 bit number and back gives the original's bytes.

The functions from 0x002CE990 to 0x002D66C0 keep what they start in values reached by their distance from `$gp`, which needs `-G8`, as in the note on small values. In 0x002D66C0, which keeps three, two instructions come out swapped, the first value's store and the step before the second call. None of the 28 other shapes of its C tried came closer, so its proof is by memory.
