/* A second file of the made-up program, built with -G8, so its small value is reached through $gp. */
int gSmall = 5;

/* Bump, @Bump: adds to a small value */
int Bump(int x) {
  gSmall += x;
  return gSmall;
}

/* Put, @Put: puts two floats in a pair, which the file keeps in .lit4 at -G8 */
void Put(float *to) {
  to[0] = 1.6f;
  to[1] = 0.8f;
}
