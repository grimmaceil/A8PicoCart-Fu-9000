/* In place of libxmp's: its file calls over the sector list (trk.c) */
#ifndef TRK_HIO
#define TRK_HIO
typedef struct { long size, pos; int error; } HIO_HANDLE;
int8_t hio_read8s(HIO_HANDLE *); uint8_t hio_read8(HIO_HANDLE *); uint16_t hio_read16l(HIO_HANDLE *), hio_read16b(HIO_HANDLE *);
uint32_t hio_read32l(HIO_HANDLE *), hio_read32b(HIO_HANDLE *); size_t hio_read(void *, size_t, size_t, HIO_HANDLE *);
int hio_seek(HIO_HANDLE *, long, int), hio_error(HIO_HANDLE *), hio_eof(HIO_HANDLE *); long hio_tell(HIO_HANDLE *), hio_size(HIO_HANDLE *);
/* the loaders, by name (no table of pointers: tests/stack_room.sh). test: 0 it is one */
#define TRK_LOADER(n) int n##_test(HIO_HANDLE *, char *, const int), n##_load(struct module_data *, HIO_HANDLE *, const int);
TRK_LOADER(xm) TRK_LOADER(flt) TRK_LOADER(mod) TRK_LOADER(it) TRK_LOADER(s3m) TRK_LOADER(mmd1) TRK_LOADER(mmd3) TRK_LOADER(med4) TRK_LOADER(st)
#endif
