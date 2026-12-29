// Twins of two functions of The Sims's boot program, SLUS_205.73, that switching on and the logos run: how a tree is
// kept even after an entry goes in or comes out, by the color each entry has, red or black. Each is named by its address
// in the comment above it, and calls the twins that turn an entry below another in logos-keys.c and menu-steps.c.

typedef unsigned int u32;

/** a tree's entry: those before and after it and the one above it, and whether it's red */
typedef struct entry { struct entry *before, *after, *above; u32 kept[2]; int red; } entry;
/** a tree, whose third word leads to the entry above all others */
typedef struct { u32 kept[2]; entry *top; } tree;

// the twins that put an entry below the one after it, and below the one before it
void turn_00320EF0(tree *in, entry *at);
void turn_00320F58(tree *in, entry *at);

/** 0x00320FC0: a tree put right from an entry just put in it, so no red entry is right below another */
void even_out_00320FC0(tree *in, entry *at) {
  while (at != in->top && at->above->red == 1) {
    if (at->above == at->above->above->before) {
      entry *beside = at->above->above->after;
      if (beside->red == 1) {
        at->above->red = 0;
        beside->red = 0;
        at->above->above->red = 1;
        at = at->above->above;
      } else {
        if (at == at->above->after) {
          at = at->above;
          turn_00320EF0(in, at);
        }
        at->above->red = 0;
        at->above->above->red = 1;
        turn_00320F58(in, at->above->above);
      }
    } else {
      entry *beside = at->above->above->before;
      if (beside->red == 1) {
        at->above->red = 0;
        beside->red = 0;
        at->above->above->red = 1;
        at = at->above->above;
      } else {
        if (at == at->above->before) {
          at = at->above;
          turn_00320F58(in, at);
        }
        at->above->red = 0;
        at->above->above->red = 1;
        turn_00320EF0(in, at->above->above);
      }
    }
  }
  in->top->red = 0;
}

/** 0x00321460: a tree put right from the entry that took the place of a black one just taken out of it, so every way
 *  down has as many black ones */
void even_out_00321460(tree *in, entry *at) {
  while (at != in->top && at->red == 0) {
    if (at == at->above->before) {
      entry *beside = at->above->after;
      if (beside->red == 1) {
        beside->red = 0;
        at->above->red = 1;
        turn_00320EF0(in, at->above);
        beside = at->above->after;
      }
      if (beside->before->red == 0 && beside->after->red == 0) {
        beside->red = 1;
        at = at->above;
      } else {
        if (beside->after->red == 0) {
          beside->before->red = 0;
          beside->red = 1;
          turn_00320F58(in, beside);
          beside = at->above->after;
        }
        beside->red = at->above->red;
        at->above->red = 0;
        beside->after->red = 0;
        turn_00320EF0(in, at->above);
        at = in->top;
      }
    } else {
      entry *beside = at->above->before;
      if (beside->red == 1) {
        beside->red = 0;
        at->above->red = 1;
        turn_00320F58(in, at->above);
        beside = at->above->before;
      }
      if (beside->after->red == 0 && beside->before->red == 0) {
        beside->red = 1;
        at = at->above;
      } else {
        if (beside->before->red == 0) {
          beside->after->red = 0;
          beside->red = 1;
          turn_00320EF0(in, beside);
          beside = at->above->before;
        }
        beside->red = at->above->red;
        at->above->red = 0;
        beside->before->red = 0;
        turn_00320F58(in, at->above);
        at = in->top;
      }
    }
  }
  at->red = 0;
}
