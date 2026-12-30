// Twin of the function of The Sims's boot program, SLUS_205.73, that switching on and the logos run at 0x002B9680: it
// keeps the controls' buttons of now, marks one word of the object it's given, and says so.

typedef unsigned int u32;

// the twin in logos-steps-002D90E8.c that this calls
void keep_002DA680(void *all);

/** 0x002B9680: the controls' buttons of now kept as a step more, and the object's word at 11180 set to 1 */
void ready_002B9680(u32 *object) {
  keep_002DA680(object);
  object[2795] = 1;
}
