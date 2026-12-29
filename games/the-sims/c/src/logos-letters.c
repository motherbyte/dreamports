// Twins of the functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run and that call no
// other: a text an object's first word leads to, made capitals or told apart from another. Each is named by its address
// in the comment above it.

typedef struct { char *text; } string;

// a letter made a capital when it's a small one
#define CAPITAL(letter) if (letter >= 'a' && letter <= 'z') letter -= 32

/** 0x0031B1A0: an object's text with its small letters made capitals, and the object given back */
string *capitals_0031B1A0(string *object) {
  char *at;
  for (at = object->text; *at; at++) {
    if (*at >= 'a' && *at <= 'z') *at -= 32;
  }
  return object;
}

/** 0x0031B308: which of an object's text and another comes first, -1 or 1, or 0 when they're the same */
int compare_0031B308(const string *object, const char *other) {
  const char *text = object->text;
  do {
    if (*text < *other) return -1;
    if (*text > *other) return 1;
    text++;
    other++;
  } while (*text || *other);
  return 0;
}

/** 0x0031B360: which of an object's text and another comes first, -1 or 1, or 0 when they're the same, with small
 *  letters taken as capitals */
int compare_capitals_0031B360(const string *object, const char *other) {
  const char *text = object->text;
  do {
    char one = *text, two;
    CAPITAL(one);
    two = *other;
    CAPITAL(two);
    if (one < two) return -1;
    if (one > two) return 1;
    text++;
    other++;
  } while (*text || *other);
  return 0;
}
