/* test_a52.c's: a card without /5200-ROM */
typedef int DIR, FIL; typedef unsigned UINT; typedef struct { unsigned fsize; char fname[64], altname[13]; } FILINFO;
enum { FA_READ = 1 };
static inline int f_opendir(DIR *d, const char *p) { (void)d, (void)p; return 1; }
static inline int f_readdir(DIR *d, FILINFO *i) { (void)d, (void)i; return 1; }
static inline int f_closedir(DIR *d) { (void)d; return 0; }
static inline int f_open(FIL *f, const char *p, int m) { (void)f, (void)p, (void)m; return 1; }
static inline int f_read(FIL *f, void *b, UINT n, UINT *r) { (void)f, (void)b, (void)n, (void)r; return 1; }
static inline int f_close(FIL *f) { (void)f; return 0; }
