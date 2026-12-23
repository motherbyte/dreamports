# The true ending starts a frame late in C unless the save it opens with says the console's time.

About: The true ending; sonic-the-moon; 0x080670C4; 0x0806832C; 0x08066D30; 0x0805E3CC

Proof: #2642; sonic-the-moon

`CreateTrueEnding` (0x080670C4) saves the game with its interrupts off before it makes the scene, as `GoToNextLevel` (0x0803D6F0) does between acts. With none of its runs told to the kit's clock, frame 11056 of `sonic-the-moon` still held the Moon Zone's registers where the original held the ending's, and the picture differed every fourth frame from there. With every run of the function told, in the order the original takes them, the picture and the sound match from frame 11040 to 15912, and the recording's three writes of its save come out the same.

The Tornado's flight hands its four clouds to 0x0806832C and the last picture's three lines are 0x08066D30, both the normal ending's, so the recording needs them too. At frame 15913 the ending calls the staff credits, 0x0805E3CC, which have no twin yet, and the game stops there.

The part isn't proven yet for a second reason: the work memory already differs as it begins, in the two stack bytes that differ from frame 9720 on, 0x03007DAC and 0x03007DF8.
