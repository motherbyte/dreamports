# Three functions of the main menu are the original's bytes only with one shape of their C

About: The main menu; 001F0290; 00205EB0; 0023B600

Proof: #2864

In 0x001F0290 of SLUS_205.73 the product's fraction is written through a union of a 64 bit word and two halves. Written as a plain 64 bit word, the compiler sets the product's kind up before it stores the fraction, where the original does so after.

In 0x00205EB0 the first loop inside the one for each player, over six buttons, and the last one, over the order of the four players, share one variable, and both loops over the buttons share the one that holds a button's bit. With a variable for each loop, all the instructions came out the same but the first loop's registers didn't. With the loop over the 64 sets sharing the same variable too, the instructions differed as well.

In 0x0023B600 the place of the row in the table is worked out again inside the loop, where an entry is put first. Kept in a variable from the start, the twin lacks the original's copy of it from one register to another.
