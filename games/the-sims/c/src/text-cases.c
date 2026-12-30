// Twins of the functions of The Sims's boot program, SLUS_205.73, that make a text's letters small or capital: the C
// library its makers were given. Each is named by its address in the comment above it, with what it reaches where the
// console keeps it, as games/the-sims/c/proof/addresses/text-cases.json names it.

/** what each letter is, a byte of bits each, after one for none: 1 for a capital, 2 for a small one */
extern const char kinds_003CE598[];

// whether a letter is of a kind
#define IS(letter, kind) ((kinds_003CE598 + 1)[(int)(letter)] & (kind))

/** 0x00344A50: a text's capitals made small, and the text given back */
char *small_00344A50(char *text) {
  char *at;
  for (at = text; *at; at++) {
    if (IS(*at, 1)) *at = ({ int letter = *at; IS(letter, 1) ? letter + 32 : letter; });
  }
  return text;
}

/** 0x00346058: a text's small letters made capitals, and the text given back */
char *capital_00346058(char *text) {
  char *at;
  for (at = text; *at; at++) {
    if (IS(*at, 2)) *at = ({ int letter = *at; IS(letter, 2) ? letter - 32 : letter; });
  }
  return text;
}
