# A table declared const lets the compiler read it before a store that the original keeps ahead of it.

About: Switching on and the logos; 00331BB0; 00338110; 00329968

Proof: #2903

0x00331BB0 of SLUS_205.73 fills in an entry of a list, with one value read from the table at 0x003A1820. With the table declared `const`, EE-GCC 2.9-ee-991111-01 at `-O2 -G0` reads it before the entry's first store, and all 181 ways tried of writing the five lines differed in 11 words or more, some of them in registers of the loop before. Declared without `const`, the first order tried, the list's length and then the entry's fields as they lie, was the original's bytes.

In 0x00338110 six numbers are moved up and put together in one line. The compiler pairs the first with the last, so their order in the line picks which are paired: from the one moved up most to the one not moved at all is the original's.

In 0x00329968 each kind is stored in a chain of `else if`, with one `return 1` after it. With a `return 1` in each, SN Systems' 2.95.2-273a joins the five stores into one and the function is 16 bytes shorter.
