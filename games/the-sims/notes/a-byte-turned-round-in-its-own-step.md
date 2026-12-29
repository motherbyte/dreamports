# A byte read back and turned round comes out the same only when the twin keeps it in a value of its own first.

About: The main menu; 00134B90; 00134C60; 00134D78

Proof: #2882

These three functions of SLUS_205.73 store a count in a byte, look at its top bit, and store it again with its sign turned round. Written in one line, SN Systems' 2.95.2-273a at `-O2 -G0` leaves out the step that cuts the count back to 8 bits, as the store cuts it anyway, and the count then moves to another register from the call on. The original's bytes come back when the count is read into an `int`, that `int` is turned round in a line of its own, and then stored. The top bit has to be asked for by moving it down 7 places: with a sign or with an `and` of 128 the test is one step shorter.
