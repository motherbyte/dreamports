// The twin of the function of The Sims's boot program, SLUS_205.73, that makes a file ready to read or write: the C
// library its makers were given. It's named by its address in the comment above it, with what it reaches where the
// console keeps it, as games/the-sims/c/proof/addresses/file-starts.json names it.

typedef unsigned int u32;

/** a file as the library keeps it, as far as this function knows it */
typedef struct {
  u32 place;
  int left_to_read, left_to_write;
  short flags, number;
  u32 buffer;
  int buffer_size;
  int line_size;
  void *cookie;
  void *read, *write, *seek, *close;
  u32 rest[9];
  void *library;
} file;

// the library's own functions that read, write, move about in and close a file
extern u32 read_0034D4C0[], write_0034D528[], seek_0034D5A8[], close_0034D610[];

/** 0x0034A990: a file made ready, empty, with its flags, its number and the functions that reach it */
void ready_0034A990(file *made, int flags, int number, void *library) {
  made->place = 0;
  made->left_to_read = 0;
  made->left_to_write = 0;
  made->flags = flags;
  made->number = number;
  made->buffer = 0;
  made->line_size = 0;
  made->cookie = made;
  made->read = read_0034D4C0;
  made->write = write_0034D528;
  made->seek = seek_0034D5A8;
  made->close = close_0034D610;
  made->library = library;
}
