# The third picture's colour blend only matches with its five-bit mask set in the loop's own start.

About: The true ending; 0x08067BF0

Proof: #2642; sonic-the-moon

`Task_TrueEndingPicture3` (0x08067BF0) blends fourteen colours from old to new, a part of each colour at a time. The console's compiler gives the original's bytes when the blended parts are masked with a variable that the `for` sets beside its counter, while the two reds are read with the number itself. With the number everywhere, or the variable set before the loop, the registers come out in another order.

Three smaller things matter as well: the green part is masked and shifted inside each branch, the blue part goes through a signed variable of its own, and the colour is joined red with green first and blue last.
