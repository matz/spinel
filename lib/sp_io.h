/* sp_io.h -- File / IO handle surface.
 *
 * sp_File is a stdio FILE* plus its (GC-managed) path/mode strings,
 * shared between the generated translation unit and lib/sp_io.c, which
 * holds the allocation-free handle ops. The string-returning readers
 * (sp_File_gets / _read / _read_n / _path) stay inline in spinel_rt.h
 * because they allocate via the hot static sp_str_alloc; moving them
 * would split the per-TU string heap. */
#ifndef SP_IO_H
#define SP_IO_H

#include <errno.h>
#include <stdio.h>
#ifdef __OpenBSD__
#include <string.h>    /* memcmp, in sp_io_pushed_left */
#include <unistd.h>    /* lseek and pread, there */
#endif
#if !defined(__APPLE__) && !defined(__GLIBC__) && !defined(__FreeBSD__) && !defined(__NetBSD__)
#include <stdio_ext.h>  /* musl __freadahead: pending stdio read-buffer bytes */
#endif
#include "sp_types.h"   /* sp_int, sp_bool */

/* A toolchain with no OS (a bare-metal newlib one) has no O_NONBLOCK stdout
   and no poll: bare puts / print / p stay on stdio, as -DSP_NO_NONBLOCK_STDOUT
   asks (docs/baremetal-exceptions.md). Here, so the program's C
   (lib/spinel_rt.h) and the runtime's sp_io.c read the same answer. */
#if !defined(SP_NO_NONBLOCK_STDOUT) && !defined(__unix__) && !defined(__APPLE__) && \
    !defined(_WIN32) && !defined(__wasi__)
#define SP_NO_NONBLOCK_STDOUT 1
#endif
#include "sp_array.h"   /* sp_IntArray (for #winsize) */

/* File.fnmatch's flags: CRuby's File::FNM_* values, which codegen emits by
   these names and sp_file_fnmatch (lib/sp_cold.c) reads */
#define SP_FNM_NOESCAPE 1
#define SP_FNM_PATHNAME 2
#define SP_FNM_DOTMATCH 4
#define SP_FNM_CASEFOLD 8
#define SP_FNM_EXTGLOB  16

typedef struct sp_File {
  FILE *fp; const char *path; const char *mode; sp_int lineno;
  unsigned char bin_flag;      /* #binmode was called (#3131) */
  unsigned char ext_enc;       /* #set_encoding chose the encoding a read with
                                  no length answers: 1 UTF-8, 2 ASCII-8BIT, 3
                                  US-ASCII (read as UTF-8 is, named as set);
                                  0, the handle's binmode decides */
  unsigned char no_autoclose;  /* #autoclose = false (#3131) */
  unsigned char is_sock;       /* a socket handle: writes bypass stdio (#2922) */
  unsigned char shut;          /* a socket's sides shut down by #close_read (1)
                                  and #close_write (2) */
  unsigned char rev_lookup;    /* a socket's #do_not_reverse_lookup is false:
                                  addr / peeraddr report the host name. Taken
                                  from the class setting when it is made */
  unsigned char sync_on;       /* #sync is true for this handle: a write reaches
                                  the descriptor at once. A socket is always
                                  sync (its writes bypass stdio); IO.pipe's
                                  WRITE end is sync in CRuby too, and without
                                  the flag a byte sat in stdio where a reader
                                  -- or an IO.select on the other end -- could
                                  not see it (#4263). */
  unsigned char frozen;        /* Object#freeze; kept here, not in the GC header,
                                  because the standard streams are static storage
                                  with no header to flip (sp_io_stdout) */
  unsigned char wown;          /* the program made this write end (IO.pipe), so
                                  its open file is the program's own: only then
                                  does sp_sock_write set O_NONBLOCK on it, as an
                                  inherited descriptor shares its flags with
                                  other processes and descriptors (2>&1) */
  unsigned char wstream;       /* SO_TYPE, asked once: 0 not yet, 1 SOCK_STREAM,
                                  2 SOCK_DGRAM, 3 other (SOCK_SEQPACKET, ...).
                                  Only a byte stream may have a write split at
                                  the send buffer's free space; only STREAM and
                                  DGRAM match send(MSG_DONTWAIT) on Linux */
  unsigned char park;          /* readiness-park kind, computed on the first
                                  read: 0 not yet asked, 1 never (a regular
                                  file is always ready), 2 park before a read
                                  that could block (#4307) */
  unsigned char own_buf;       /* reads take rbuf below, never stdio: the
                                  descriptor is non-blocking and a read that
                                  finds nothing parks in the runtime.
                                  SP_OWN_SOCK a connected stream socket,
                                  SP_OWN_PIPE a pipe's read end,
                                  SP_OWN_TTY a sync terminal */
  unsigned char park_first;    /* own_buf: the last read found nothing, so a
                                  fill on an empty rbuf parks before it reads */
  unsigned char park_first_run; /* own_buf: fills in a row that parked first */
  unsigned char rlock;         /* own_buf: held while a reader changes rbuf
                                  (sp_io_rlock, sp_io.c) */
  char *rbuf;                  /* own_buf: the bytes read and not yet taken
                                  are rbuf[rpos, rlen), in rcap bytes */
  size_t rpos, rlen, rcap;
  unsigned char closed;        /* #close ran. Once no thread is inside a read
                                  or write of it (uses below), the FILE the
                                  handle carries is the shared /dev/null
                                  sentinel, never the freed one: a thread that
                                  loads it after the close reads EOF instead
                                  of dereferencing NULL or the next accept's
                                  descriptor; every entry point tests this
                                  flag (SP_IO_OPEN) and the parks re-test it
                                  on the way back (#4546) */
  unsigned char is_file;       /* opened by File.open / File.new (a path the
                                  program named): the handle is a File, and
                                  answers the names Integer-sized files own
                                  and IO does not -- #size, #truncate. A
                                  pipe end, a socket, IO.for_fd, popen and
                                  the standard streams are IO, whatever
                                  path string they carry (#4706) */
  int fno_plus1;               /* IO.for_fd(fd, autoclose: false) wraps a dup(2)
                                  of fd so close/fin never touch the caller's
                                  descriptor; this carries the ORIGINAL fd (+1,
                                  0 = unset) so #fileno answers it (#4208) */
  unsigned int wown_gen;       /* sp_io_child_fds_gen when this wown pipe write
                                  end or own_buf handle was created (0 for
                                  inherited, for_fd, or SCM_RIGHTS handles) */
  unsigned int wnb_gen;        /* packed (sp_io_nb_clear_gen << 2) | state,
                                  accessed atomically: low 2 bits are 0 not
                                  asked, 1 O_NONBLOCK, 2 blocking (#4307);
                                  upper 30 bits are sp_io_nb_clear_gen when
                                  the flag was last checked or made */
  unsigned int uses;           /* the threads inside a descriptor read or write
                                  of this handle right now, with the top bit set
                                  once #close has begun. The FILE and its
                                  descriptor are released by whichever of the
                                  closer and those threads leaves last, so none
                                  of them reads a freed FILE or a descriptor
                                  number already reused (sp_io_use, sp_io.c) */
  struct sp_io_timeout *timeout;
  unsigned char stat_snap;     /* a File::Stat: the struct stat read when it
                                  was made follows the handle in its own
                                  allocation, so it describes that file after
                                  the path names another and after the stream
                                  closes (sp_stat_handle_new, sp_cold.c) */
  int popen_pid;               /* IO.popen without a block: the child the
                                  close reaps, setting $? (0 for none) */
  char *wbuf;                  /* unsent output bytes preserved when a parked
                                  flush of stdio output timed out or failed,
                                  or buffered output on an opaque-FILE libc */
  size_t wlen;
  _Alignas(8) unsigned long long wflush_owner; /* fiber uid + 1 currently flushing wbuf or
                                                  stdio output (0 = idle) */
  _Alignas(8) unsigned long long wactive;      /* packed (fork_gen << 32) | count of active
                                                  buffered stdio fwrite calls on this handle */
  struct sp_File *wbuf_prev;
  struct sp_File *wbuf_next;
  struct sp_File *wflush_prev;
  struct sp_File *wflush_next;
  unsigned char wlock;
  unsigned char wbuf_listed;
  unsigned char wflushing;
  unsigned char wwhole;     /* the owner writes past wbuf (sp_io_write_whole): nothing is held to flush */
  unsigned char wflush_listed;
  unsigned char wclosing;
  size_t ahead;                /* of the bytes stdio holds, the last ones that
                                  a read(n) left: CRuby's reads just its n, so
                                  they are not a buffer to it, and #sysread and
                                  #sysseek take the stream (sp_io_buffered) */
} sp_File;

sp_RbVal sp_File_timeout(sp_File *f);
sp_File *sp_io_set_timeout(sp_File *f, sp_RbVal value, double seconds);
double sp_io_timeout_seconds(sp_File *f);
const char *sp_File_read_timed(sp_File *f, sp_int n);
sp_File *sp_io_wait_events(sp_File *f, double timeout, sp_int kind);
int sp_io_readiness_fd(sp_File *f, int *buffered);
/* IO.copy_stream of a file range to a socket uses sendfile(2) here */
#if defined(__APPLE__) || defined(__linux__) || defined(__FreeBSD__)
#define SP_IO_SENDFILE 1
#endif
#ifdef SP_IO_SENDFILE
sp_int sp_io_sendfile(sp_File *src, sp_File *dst, sp_int offset, sp_int length);
#endif
FILE *sp_io_hold(sp_File *f);      /* a use of the stream, NULL once a close began */
void sp_io_release(sp_File *f);   /* drops sp_io_hold's use */

/* Object#frozen? / #freeze on a handle. A nil slot is nil's answer: frozen. */
sp_bool sp_io_frozen(sp_File *f);
sp_File *sp_io_freeze(sp_File *f);
/* Object#== on two handles: identity, except that two File::Stat handles
   compare as Comparable does for File::Stat -- by modification time. <=> reads
   the same way (0 / nil, or the mtime order of two stats), boxed; to_s is
   Object's #<Class:0xADDR> under the class the handle presents as. */
sp_bool sp_io_eq(sp_File *a, sp_File *b);
sp_RbVal sp_io_cmp(sp_File *a, sp_RbVal other);
const char *sp_io_to_s(sp_File *f);
const char *sp_stat_inspect(sp_File *f);   /* NULL for a handle that is no File::Stat */

/* File.open(path, mode) -> GC-managed handle (block form is codegen-only). */
sp_File *sp_File_open(const char *path, const char *mode);
/* pipe(2) wrapper. 0 ok, -1 error. */
int sp_io_make_pipe(int fds[2]);
void sp_io_check_fd(int fd);   /* lib/sp_cold.c: raises for a descriptor of the runtime */
void sp_io_pipe_or_raise(int fds[2]);   /* the pipe, or CRuby's Errno for one the system refuses */
/* IO.pipe end: wrap a raw pipe fd in a GC-managed sp_File. */
sp_File *sp_io_fdopen(int fd, const char *mode);
sp_File *sp_io_fdopen_ex(int fd, const char *mode, int owns_fd);
sp_File *sp_File_open_perm(const char *path, const char *mode, sp_oint perm);   /* a nil perm is CRuby's default, 0666 */
int sp_io_mode_open_flags(const char *m);   /* the open(2) flags of a mode string, -1 for one File.open refuses */
const char *sp_io_fdopen_mode(int fl);      /* the stdio mode that fits those flags */
int sp_open_fifo_aware(const char *path, int fl, int perm);   /* open(2) that lets the other green threads run while a FIFO waits (lib/sp_cold.c) */
/* Wrap a connected/listening socket fd. Reads stay on the buffered FILE* so
   #gets and friends work, except a connected stream socket's, which take a
   buffer of the handle's own (own_buf); writes bypass stdio straight to
   write(2), matching CRuby sockets' sync = true. `kind` labels the handle
   ("tcp", "tcpserver", ...) for #class rendering. (#2922) */
sp_File *sp_io_fdopen_sock(int fd, const char *kind);
#define SP_OWN_SOCK 1
#define SP_OWN_PIPE 2
#define SP_OWN_TTY  3   /* a terminal made sync, whose stdio stream is unbuffered (sp_File_set_sync) */
/* IO.for_fd / IO.new over a connected stream socket, or over a pipe's read
   end that is non-blocking: the handle takes own_buf. */
void sp_io_take_own_buf(sp_File *f);
/* IO.pipe's read end over fd: a non-blocking descriptor read through
   own_buf. */
sp_File *sp_io_pipe_reader(int fd);
sp_File *sp_io_pipe_writer(int fd);
/* IO#putc's byte: through stdio, or straight to the descriptor (own_buf). */
void sp_File_put_byte(sp_File *f, int c);
/* ...and its String's first character, of len bytes in all (len > 0) */
void sp_File_put_char(sp_File *f, const char *s, size_t len);
/* Access-mode checks retain closed-stream error precedence. */
void sp_io_check_readable(sp_File *f);
void sp_io_check_writable(sp_File *f);
void sp_io_read_settle(sp_File *f);    /* before a write: nothing left of a buffered read */
int sp_io_seek(sp_File *f, off_t off, int whence);   /* fseeko that leaves no buffer */
void sp_io_flush_writable(sp_File *f);
void sp_io_write_settle(sp_File *f);   /* before a read or a seek: nothing left to write */
int sp_io_fd_use(sp_File *f);         /* the descriptor, with a use of the handle held */
void sp_io_fd_unuse(sp_File *f);      /* drop it; errno is kept */
int sp_io_fd_park_use(sp_File *f, int *parked);   /* descriptor use that #reopen does not wait on */
void sp_io_fd_park_unuse(sp_File *f, int parked); /* drop it; errno is kept */
void sp_io_flush_for_size(sp_File *f); /* File#size's flush, raising as a write does */
void sp_io_stdout_check_frozen(void);
extern int sp_io_stdout_raw;   /* bare output leaves stdio out (sp_io_stdout_put_raw) */
extern int sp_io_stdout_closed;   /* the STDOUT handle is closed: bare output raises IOError */
void sp_io_stdout_put_raw(const char *s, size_t n, int nl);
void sp_io_stdout_rest(const char *s, size_t n, int nl, size_t put, int err);
/* Parks until a read on f would not block. 0 when the wait was a terminal's
   VTIME (VMIN 0) and no byte came in it: the read's answer is then nothing, as
   the terminal's own read would have answered after the same wait, and the
   caller answers its end-of-stream form without reading (a read would start
   the terminal's VTIME over). 1 otherwise. */
int sp_io_wait_readable(sp_File *f);
void sp_io_wait_fd_readable(int fd);
/* Held around a fork that execs, and around a pipe whose close-on-exec flag
   is set after it is made (no pipe2): no child inherits a half-made pipe */
void sp_fork_exec_lock(void);
void sp_fork_exec_unlock(void);
/* Park until the handle can take bytes (a socket, or an IO.pipe write end). */
void sp_io_wait_writable(sp_File *f);
/* The reads of a handle with own_buf set (lib/sp_io.c). */
int sp_io_rbuf_fill(sp_File *f);
int sp_io_rbuf_fill_upto(sp_File *f, size_t n);
int sp_io_rbuf_getc(sp_File *f);
void sp_io_rbuf_ungetc(sp_File *f, int c);
size_t sp_io_rbuf_read(sp_File *f, void *buf, size_t n);
ssize_t sp_io_rbuf_getline(sp_File *f, char **buf, size_t *cap);
char *sp_io_rbuf_getdelim_str(sp_File *f, int delim, int chomp);
char *sp_io_rbuf_getsep_str(sp_File *f, const char *sep, size_t sl, int bin, int chomp, int *ended_out);
size_t sp_io_rbuf_take_until(sp_File *f, char *buf, size_t len, size_t max_take, const char *sep, size_t sl, int bin, int *ended_out);
char *sp_io_rbuf_fgets(sp_File *f, char *buf, int size);
size_t sp_io_rbuf_read_into(sp_File *f, char *buf, size_t n);
size_t sp_io_rbuf_take(sp_File *f, void *buf, size_t n);
/* A stdio read that came back short raises the stream's read error, as
   CRuby's io_fillbuf does (fillbuf 1) or its io_fread (fillbuf 0); EAGAIN
   and EINTR stay the end of the stream. sp_io_read_errno clears the error
   and returns its errno, 0 for none or a transient one. */
int sp_io_read_errno(sp_File *f);
SP_NORETURN void sp_io_raise_read_error(sp_File *f, int e, int fillbuf);
/* An error flag a write or an earlier read left on the stream is cleared
   before a stdio read, so the flag after the read is that read's own. So is
   its end-of-file flag: a read that found no byte (a file read to its end
   that grows, a terminal in a polling mode with no key yet) does not end
   the handle, and the next read asks the descriptor again, as CRuby's
   reads do; stdio answered every read after it from the flag, so a
   `getbyte` that once found nothing found nothing ever after. */
static inline void sp_io_clear_stale(FILE *fp) {
  if (ferror(fp) || feof(fp)) clearerr(fp);
}
/* The stream of a handle, for one stdio or descriptor call that a #close on
   another thread could free it under: a use of the handle (sp_io_use), which
   raises IOError once a close has begun. The caller reads the call's error,
   drops the use, which keeps errno, and raises after it. The runtime without
   threads takes no use: no other thread runs during the call, and the raise
   of a signal can leave the call (SP_SIG_BLOCKING) with the use still
   counted. */
#ifdef SP_THREADS
FILE *sp_io_enter(sp_File *f);
void sp_io_leave(sp_File *f);
#else
static inline FILE *sp_io_enter(sp_File *f) { return f->fp; }
static inline void sp_io_leave(sp_File *f) { (void)f; }
#endif
/* Readers of an IO handle's stream call these instead of stdio: each is the
   stdio call of the same name on the handle's FILE, or, for a handle with
   own_buf, the same answer from rbuf. A read of more bytes than
   sp_io_pending answers can park on such a handle, so a caller that reads
   into a String holds it rooted (SP_GC_ROOT_STR) across the read. */
static inline size_t sp_io_held(sp_File *f);
/* The ahead bytes of a handle (sp_File), around the reads of stdio; the caller
   holds a use. A read that fills a buffer in CRuby (a line, a byte) makes them
   a buffer where it has none left, and so does one that went into them. */
static inline void sp_io_ahead_fill(sp_File *f) {
  size_t a = SP_ATOMIC_LOAD(&f->ahead, __ATOMIC_RELAXED);
  if (SP_UNLIKELY(a) && sp_io_held(f) <= a) SP_ATOMIC_STORE(&f->ahead, 0, __ATOMIC_RELAXED);
}
/* The bytes held that are a buffer in CRuby too. */
static inline size_t sp_io_ahead_split(sp_File *f) {
  if (f->own_buf) return sp_io_held(f);   /* (ahead counts stdio's: a reopen can leave one) */
  size_t h = sp_io_held(f), a = SP_ATOMIC_LOAD(&f->ahead, __ATOMIC_RELAXED);
  return h > a ? h - a : h == a ? 0 : h;
}
/* After a read of n bytes where buffered (sp_io_ahead_split) was a buffer: one
   with no buffer left reads the descriptor itself. fills says the read then
   goes on through a buffer, as read(n) does past the end of one. */
static inline void sp_io_ahead_read(sp_File *f, size_t buffered, size_t n, int fills) {
  if (buffered && n < buffered) return;
  size_t a = buffered && n > buffered && fills ? 0 : sp_io_held(f);
  SP_ATOMIC_STORE(&f->ahead, a, __ATOMIC_RELAXED);
}
/* After a line read of got bytes: past the buffer, CRuby filled another. */
static inline void sp_io_ahead_line(sp_File *f, size_t buffered, size_t got) {
  if (got > buffered) SP_ATOMIC_STORE(&f->ahead, 0, __ATOMIC_RELAXED);
}
static inline int sp_io_getc(sp_File *f) {
  if (f->own_buf) return sp_io_rbuf_getc(f);
  FILE *fp = sp_io_enter(f);
  sp_io_clear_stale(fp);
  sp_io_ahead_fill(f);
  int c = SP_SIG_BLOCKING(fgetc(fp));
  int e = c == EOF ? sp_io_read_errno(f) : 0;
  sp_io_leave(f);
  if (e) sp_io_raise_read_error(f, e, 1);
  return c;
}
static inline void sp_io_ungetc(sp_File *f, int c) {
  if (f->own_buf) { sp_io_rbuf_ungetc(f, c); return; }
  FILE *fp = sp_io_enter(f);
  /* (a byte read out of the ahead bytes made them a buffer, which putting it
     back does not undo) */
  size_t a = SP_ATOMIC_LOAD(&f->ahead, __ATOMIC_RELAXED);
  if (SP_UNLIKELY(a) && sp_io_held(f) < a) SP_ATOMIC_STORE(&f->ahead, 0, __ATOMIC_RELAXED);
  ungetc(c, fp);
  sp_io_leave(f);
}
/* sp_io_fread's read with its error in *err, for a caller that holds a use
   of the handle (sp_io_use) and releases it before the raise */
static inline size_t sp_io_fread_err(sp_File *f, void *buf, size_t n, int *err) {
  *err = 0;
  if (f->own_buf) return sp_io_rbuf_read(f, buf, n);
  sp_io_clear_stale(f->fp);
  size_t buffered = sp_io_ahead_split(f);
  size_t got = SP_SIG_BLOCKING(fread(buf, 1, n, f->fp));
  sp_io_ahead_read(f, buffered, n, 1);
  if (got < n) *err = sp_io_read_errno(f);
  return got;
}
static inline size_t sp_io_fread(sp_File *f, void *buf, size_t n) {
  int e;
  if (f->own_buf) return sp_io_rbuf_read(f, buf, n);
  (void)sp_io_enter(f);
  size_t got = sp_io_fread_err(f, buf, n, &e);
  sp_io_leave(f);
  if (e) sp_io_raise_read_error(f, e, 0);
  return got;
}
static inline ssize_t sp_io_getdelim(sp_File *f, char **buf, size_t *cap, int delim) {
  FILE *fp = sp_io_enter(f);
  sp_io_clear_stale(fp);
  sp_io_ahead_fill(f);
  size_t buffered = sp_io_ahead_split(f);
  ssize_t got = SP_SIG_BLOCKING(getdelim(buf, cap, delim, fp));
  if (got > 0) sp_io_ahead_line(f, buffered, (size_t)got);
  /* glibc returns a partial line with the error set */
  int e = sp_io_read_errno(f);
  sp_io_leave(f);
  if (e) {   /* the raise does not come back to free the caller's buffer */
    free(*buf); *buf = NULL; *cap = 0;
    sp_io_raise_read_error(f, e, 1);
  }
  return got;
}
static inline ssize_t sp_io_getline(sp_File *f, char **buf, size_t *cap) {
  if (f->own_buf) return sp_io_rbuf_getline(f, buf, cap);
  return sp_io_getdelim(f, buf, cap, '\n');
}
static inline char *sp_io_fgets(sp_File *f, char *buf, int size) {
  if (f->own_buf) return sp_io_rbuf_fgets(f, buf, size);
  FILE *fp = sp_io_enter(f);
  sp_io_clear_stale(fp);
  sp_io_ahead_fill(f);
  size_t buffered = sp_io_ahead_split(f);
  char *r = SP_SIG_BLOCKING(fgets(buf, size, fp));
  if (r) sp_io_ahead_line(f, buffered, strlen(r));
  int e = r ? 0 : sp_io_read_errno(f);
  sp_io_leave(f);
  if (e) sp_io_raise_read_error(f, e, 1);
  return r;
}
/* Bytes stdio has already buffered for this stream. They are readable without
   a read(2), so a drain of exactly this many cannot block -- which is what
   lets a slurp fill from a pipe without ever sitting in the kernel. For a
   handle with own_buf, the bytes rbuf holds: read without its lock, so a
   hint another reader can make stale, never a count to copy. For another
   handle the caller holds a use of it. */
static inline size_t sp_io_pending(sp_File *f) {
  if (f->own_buf) {
    size_t len = SP_ATOMIC_LOAD(&f->rlen, __ATOMIC_RELAXED), pos = SP_ATOMIC_LOAD(&f->rpos, __ATOMIC_RELAXED);
    return len > pos ? len - pos : 0;
  }
  FILE *fp = f->fp;
  if (!fp) return 0;
#if defined(__GLIBC__)
  return fp->_IO_read_end > fp->_IO_read_ptr ? (size_t)(fp->_IO_read_end - fp->_IO_read_ptr) : 0;
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__)
  /* while the ungetc buffer _ub is in use, _r counts its bytes and _ur the
     buffered bytes after them; NetBSD keeps _ub first in the extension _ext
     points to */
  size_t n = fp->_r > 0 ? (size_t)fp->_r : 0;
#if defined(__NetBSD__)
  const struct __sbuf *ub = (const struct __sbuf *)fp->_ext._base;
  if (ub && ub->_base && fp->_ur > 0) n += (size_t)fp->_ur;
#else
  if (fp->_ub._base && fp->_ur > 0) n += (size_t)fp->_ur;
#endif
  return n;
#elif defined(__ANDROID__)
  /* bionic's FILE is opaque, but it is BSD stdio's, with a layout bionic
     keeps for the NDK (libc/stdio/local.h): as on NetBSD, _ext points to the
     ungetc buffer _ub, and while it is in use _r counts its bytes and _ur
     the buffered bytes after them */
  struct sp_sbuf { unsigned char *_base; size_t _size; };
  const struct {
    unsigned char *_p;
    int _r, _w;
#if defined(__LP64__)
    int _flags, _file;
#else
    short _flags, _file;
#endif
    struct sp_sbuf _bf;
    int _lbfsize;
    void *_cookie, *_close, *_read, *_seek, *_write;
    struct sp_sbuf _ext;
    unsigned char *_up;
    int _ur;
  } *bsd = (const void *)fp;
  size_t n = bsd->_r > 0 ? (size_t)bsd->_r : 0;
  const struct sp_sbuf *ub = (const struct sp_sbuf *)bsd->_ext._base;
  if (ub && ub->_base && bsd->_ur > 0) n += (size_t)bsd->_ur;
  return n;
#else
  return __freadahead(fp);   /* musl */
#endif
}
/* The caller holds a use. Recount under the stream lock so a read that
   consumed some buffered bytes cannot make this drain wait for more. */
static inline size_t sp_io_take(sp_File *f, void *buf, size_t n) {
  if (f->own_buf) return sp_io_rbuf_take(f, buf, n);
  FILE *fp = f->fp;
  flockfile(fp);
  size_t pending = sp_io_pending(f), buffered = sp_io_ahead_split(f);
  if (n > pending) n = pending;
  size_t got = fread(buf, 1, n, fp);
  sp_io_ahead_read(f, buffered, n, 0);
  funlockfile(fp);
  return got;
}
/* The bytes stdio holds behind a backup buffer, which sp_io_pending does not
   count: glibc puts a pushed-back byte that differs from the one read in a
   buffer of its own and keeps the read-ahead aside. 0x100 is its
   _IO_IN_BACKUP. A read(2) under the stream would step over them. */
static inline size_t sp_io_behind_backup(FILE *fp) {
#if defined(__GLIBC__)
  if ((fp->_flags & 0x100) && fp->_IO_save_end > fp->_IO_save_base)
    return (size_t)(fp->_IO_save_end - fp->_IO_save_base);
#else
  (void)fp;
#endif
  return 0;
}
/* All the bytes held to read, the pushed-back ones among them. */
static inline size_t sp_io_held(sp_File *f) {
  size_t n = sp_io_pending(f);
  return f->own_buf || !f->fp ? n : n + sp_io_behind_backup(f->fp);
}
/* Whether CRuby would hold a buffer of this stream too: what #sysread and
   #sysseek refuse. */
int sp_io_buffered(sp_File *f);
/* Whether glibc reads from a backup buffer, emptied or not. */
static inline int sp_io_in_backup(FILE *fp) {
#if defined(__GLIBC__)
  return (fp->_flags & 0x100) != 0;
#else
  (void)fp;
  return 0;
#endif
}
/* Whether a seek would drop a pushed-back byte that is still to be read: one
   held in a buffer of its own, as a byte pushed back in place is the file's.
   Where the FILE is opaque, took says the reads have gone past what was held. */
static inline int sp_io_pushed_left(FILE *fp, int took) {
#if defined(__GLIBC__)
  (void)took;
  return (fp->_flags & 0x100) && fp->_IO_read_ptr < fp->_IO_read_end;
#elif defined(__NetBSD__)
  (void)took;
  const struct __sbuf *ub = (const struct __sbuf *)fp->_ext._base;
  return ub && ub->_base && fp->_r > 0;
#elif defined(__APPLE__) || defined(__FreeBSD__)
  (void)took;
  return fp->_ub._base && fp->_r > 0;
#elif defined(__OpenBSD__)
  /* FILE is opaque: a byte pushed back that differs from the one read is
     held next, and is not the file's at that offset */
  (void)took;
  size_t held = __freadahead(fp), n = 0;
  if (!held) return 0;
  const char *p = __freadptr(fp, &n);
  off_t at = lseek(fileno(fp), 0, SEEK_CUR) - (off_t)held;
  if (!p || at < 0) return 1;
  char file[4096];
  for (size_t i = 0, m; i < n; i += m) {
    m = n - i < sizeof file ? n - i : sizeof file;
    if (pread(fileno(fp), file, m, at + (off_t)i) != (ssize_t)m || memcmp(file, p + i, m) != 0) return 1;
  }
  return 0;
#else
  (void)fp;
  return !took;
#endif
}
/* Whether sp_io_output can expose stdio's buffered output bytes directly.
   Where it cannot (musl and other opaque-FILE libcs), buffered writes to
   parkable handles stay in sp_File.wbuf rather than FILE so an EAGAIN
   flush cannot discard them. */
#ifndef SP_IO_STDIO_WBUF_READABLE
#if defined(__GLIBC__) || defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__) || defined(__ANDROID__)
#define SP_IO_STDIO_WBUF_READABLE 1
#else
#define SP_IO_STDIO_WBUF_READABLE 0
#endif
#endif
/* The output stdio holds, not yet written to the descriptor: its length, and
   in *base its bytes, NULL where the FILE is opaque (musl). */
static inline size_t sp_io_output(FILE *fp, const char **base) {
  *base = NULL;
#if defined(__GLIBC__)
  if (fp->_IO_write_ptr <= fp->_IO_write_base) return 0;
#if SP_IO_STDIO_WBUF_READABLE
  *base = fp->_IO_write_base;
#endif
  return (size_t)(fp->_IO_write_ptr - fp->_IO_write_base);
#elif defined(__APPLE__) || defined(__FreeBSD__) || defined(__NetBSD__)
  if (!(fp->_flags & __SWR) || !fp->_bf._base || fp->_p <= fp->_bf._base) return 0;
#if SP_IO_STDIO_WBUF_READABLE
  *base = (const char *)fp->_bf._base;
#endif
  return (size_t)(fp->_p - fp->_bf._base);
#elif defined(__ANDROID__)
  /* BSD stdio's leading fields, as in sp_io_pending; 8 is __SWR */
  const struct {
    unsigned char *_p;
    int _r, _w;
#if defined(__LP64__)
    int _flags, _file;
#else
    short _flags, _file;
#endif
    struct { unsigned char *_base; size_t _size; } _bf;
  } *bsd = (const void *)fp;
  if (!(bsd->_flags & 8) || !bsd->_bf._base || bsd->_p <= bsd->_bf._base) return 0;
#if SP_IO_STDIO_WBUF_READABLE
  *base = (const char *)bsd->_bf._base;
#endif
  return (size_t)(bsd->_p - bsd->_bf._base);
#else
  return __fpending(fp);
#endif
}
/* IO#read with no count on a handle whose read can block: fill to EOF,
   parking between refills instead of sitting in the kernel (#4307). */
const char *sp_slurp_stream_parked(sp_File *f);
sp_int sp_File_write(sp_File *f, const char *s);
sp_int sp_File_write_bin(sp_File *f, const char *s);
void sp_File_write_bytes(sp_File *f, const char *s, size_t n);   /* one write, parking as IO#write does */
sp_int sp_File_syswrite(sp_File *f, const char *s, size_t n);
sp_int sp_File_write_poly(sp_File *f, sp_RbVal v);
sp_int sp_File_syswrite_poly(sp_File *f, sp_RbVal v);
sp_int sp_File_close(sp_File *f);

/* Every operation on a handle whose descriptor is gone raises IOError in
   CRuby. Some of the read side already did; the write side and the position
   queries answered a seed instead, so a write to a closed socket looked like
   a successful send of zero bytes and the loss went unnoticed. The byte and
   character readers, the flag accessors and the descriptor queries answered
   nil, EOF or a default the same way, so a program that kept using a handle
   it had closed ran on silently. #closed?, #close, #inspect and #path stay
   exempt: they are the ones that are meant to work on a closed handle. The
   metadata a File answers by its path (#size, #mtime, #chmod ...) still
   answers here where CRuby raises: a File::Stat rides this same struct with
   no descriptor, so that check cannot be this one. */
SP_NORETURN SP_COLD void sp_io_raise_closed(void);
/* The loads are atomic because another thread's close writes both fields. */
#define SP_IO_OPEN(f) do { if (!(f) || !SP_ATOMIC_LOAD(&(f)->fp, __ATOMIC_RELAXED) || \
                               SP_ATOMIC_LOAD(&(f)->closed, __ATOMIC_RELAXED)) sp_io_raise_closed(); } while (0)
/* The FILE a closed handle carries (see sp_File.closed): /dev/null, opened once. */
FILE *sp_io_closed_sentinel(void);
sp_bool sp_File_closed_p(sp_File *f);
/* The handle flags codegen read straight off the struct (#lineno, #sync,
   #autoclose? and their setters): through here so a closed handle answers
   IOError for them too. #lineno= and #sync= answer their value, which is the
   expression's; #autoclose='s emitter keeps its own operand. */
sp_int  sp_File_lineno(sp_File *f);
sp_int  sp_File_set_lineno(sp_File *f, sp_int n);
/* $.: the line number of the last line a reader took */
extern sp_int sp_last_lineno;
sp_int sp_set_last_lineno(sp_int n);   /* `$. = n` (ARGF's count too) */
sp_bool sp_File_sync_p(sp_File *f);
sp_bool sp_File_set_sync(sp_File *f, sp_bool on);
sp_bool sp_File_autoclose_p(sp_File *f);
void    sp_File_set_autoclose(sp_File *f, sp_bool on);
const char *sp_File_inspect(sp_File *f);
const char *sp_io_kind_name(sp_File *f);
sp_File *sp_sock_accept(sp_File *f);
sp_int sp_sock_sysaccept(sp_File *f);
sp_RbVal sp_sock_sysaccept_answer(sp_File *f);
sp_File *sp_sock_accept_nb(sp_File *f, sp_bool exc);
sp_RbVal sp_sock_accept_answer(sp_File *srv, sp_File *conn);
const char *sp_sock_read_nb(sp_File *f, sp_int len, sp_bool exc, sp_bool is_recv, sp_bool *eof);
/* the byte count, or nil when the call would block (exception: false) */
sp_oint sp_sock_write_nb(sp_File *f, const char *data, sp_bool exc);
sp_oint sp_sock_write_nb_bin(sp_File *f, const char *data, sp_bool exc);
sp_oint sp_sock_write_nb_n(sp_File *f, const char *data, size_t len, sp_bool exc);
sp_oint sp_sock_write_nb_poly(sp_File *f, sp_RbVal v, sp_bool exc);
sp_oint sp_sock_connect_nb(sp_File *f, const char *host, sp_int port, sp_bool exc);
/* Addrinfo-form connect_nonblock (already-resolved endpoint) */
sp_oint sp_sock_connect_nb_sa(sp_File *f, const char *sa, sp_int salen,
                                 sp_bool exc);
sp_bool sp_io_is_a(sp_File *f, const char *cls);
/* A removed entry passes lookup on. An undef stops it, including
   builtin fallback. Other keys name the selected class. */
enum { SP_IO_PICK_REMOVED = -2, SP_IO_PICK_INHERIT = -1, SP_IO_PICK_UNDEF = 0x7ffffffe, SP_IO_PICK_MISS = 0x7fffffff };
/* Of the reopened IO classes names[] (NULL-ended), the one nearest the
   handle's kind up its class chain: its idx[] entry, or SP_IO_PICK_MISS. */
int sp_io_pick_class(sp_File *f, const char *const *names, const int *idx);
sp_bool sp_io_instance_of(sp_File *f, const char *cls);
sp_File *sp_sock_udp_new(sp_int family);
const char *sp_sock_gethostname(void);
sp_int sp_sock_named_const(const char *name, sp_int is_family);
sp_int sp_sock_addrinfo_hint(sp_RbVal v, sp_int is_family);
sp_PolyArray *sp_sock_getaddrinfo(const char *host, sp_int port, sp_int family, sp_int socktype, sp_int protocol,
                                  sp_int flags, int rl);
sp_int sp_sock_hint_int(sp_RbVal v);
sp_int sp_sock_hint_arg(sp_RbVal v, sp_int is_family);
const char *sp_sock_getaddress(const char *host);
sp_Addrinfo *sp_sock_address(sp_File *f, sp_int peer);
const char *sp_sock_getname(sp_File *f, sp_int peer);
/* BasicSocket.do_not_reverse_lookup (shared by every socket class) and the
   per-socket flag a new socket takes from it */
extern sp_bool sp_sock_dnrl_default;
sp_bool sp_sock_dnrl(sp_File *f);
void sp_sock_set_dnrl(sp_File *f, sp_bool on);
/* Packed sockaddr strings: what Socket.sockaddr_in / Socket.pack_sockaddr_in,
   Socket.pack_sockaddr_un and Addrinfo#to_sockaddr answer, and what the 1-arg
   connect_nonblock takes. Byte strings -- they carry NUL. */
const char *sp_sock_pack_sockaddr_in(sp_int port, const char *host);
const char *sp_sock_pack_sockaddr_un(const char *path);
const char *sp_addrinfo_to_sockaddr(sp_Addrinfo *a);
sp_PolyArray *sp_sock_unpack_sockaddr_in(const char *sa);
const char *sp_sock_unpack_sockaddr_un(const char *sa);
sp_File *sp_sock_new(sp_int domain, sp_int type, sp_int proto);
sp_PolyArray *sp_sock_tcp_server_sockets(const char *host, sp_int port);
sp_File *sp_sock_for_fd(sp_int fd, sp_int kind);
void sp_sock_socketpair(sp_int domain, sp_int type, sp_int proto, int fds[2]);
sp_File *sp_sock_pair_handle(int fds[2], int i, sp_int is_unix);
sp_File *sp_sock_unix_server(const char *path);
sp_File *sp_sock_unix_connect(const char *path);
/* TCPServer.new(host, port) (a NULL host for TCPServer.new(port)) and
   TCPSocket.new(host, port) */
sp_File *sp_sock_tcp_server(const char *host, sp_int port);
sp_File *sp_sock_tcp_client(const char *host, sp_int port);
/* Socket.unix(path) / Socket.tcp(host, port): the connection as a Socket */
sp_File *sp_sock_unix_socket(const char *path);
sp_File *sp_sock_tcp_socket(const char *host, sp_int port);
/* TCPSocket.new(host, port, connect_timeout: seconds); negative is no limit */
sp_File *sp_sock_tcp_connect_from(const char *host, sp_int port, sp_RbVal local_host, sp_RbVal local_port, sp_RbVal timeout);
sp_File *sp_sock_tcp_socket_from(const char *host, sp_int port, sp_RbVal local_host, sp_RbVal local_port, sp_RbVal timeout);
sp_int sp_sock_bind(sp_File *f, const char *host, sp_int port);
sp_int sp_sock_connect(sp_File *f, const char *host, sp_int port);
/* Socket#bind / #connect with a packed sockaddr */
sp_int sp_sock_bind_sa(sp_File *f, const char *sa, sp_int salen);
sp_int sp_sock_connect_sa(sp_File *f, const char *sa, sp_int salen);
sp_int sp_sock_send(sp_File *f, const char *data, sp_int len, sp_int flags);
sp_int sp_sock_send_to(sp_File *f, const char *data, sp_int len, sp_int flags, const char *host, sp_int port);
sp_int sp_sock_send_sa(sp_File *f, const char *data, sp_int len, sp_int flags, const char *sa);
sp_int sp_sock_shutdown(sp_File *f, sp_int how);
sp_int sp_sock_const(const char *n);
sp_int sp_sock_const_get(const char *name);
sp_bool sp_sock_const_defined(const char *n);
int sp_sock_const_lookup(const char *name, int defined, sp_int *v);
const char *sp_sock_const_at(size_t i, sp_int *v);
const char *sp_sock_recv(sp_File *f, sp_int len);
sp_PolyArray *sp_sock_recvfrom(sp_File *f, sp_int len);
const char *sp_sock_recv_flags(sp_File *f, sp_int len, sp_int flags);
sp_PolyArray *sp_sock_recvfrom_flags(sp_File *f, sp_int len, sp_int flags);
/* #recvfrom_nonblock: the pair, nil at a stream's end, or nil with *wait set
   for :wait_readable (exc 0) */
void sp_sock_recvfrom_nb_require(sp_File *f);
sp_RbVal sp_sock_recvfrom_nb(sp_File *f, sp_int len, sp_int flags, struct sp_String_s *out, sp_bool exc, sp_bool *wait);
sp_RbVal sp_sock_recv_nb(sp_File *f, sp_int len, sp_int flags, struct sp_String_s *out, sp_bool exc, sp_bool *wait);
/* #recvmsg and #sendmsg, and their _nonblock forms (lib/sp_io.c) */
void sp_sock_msg_require(sp_File *f, const char *m);
int sp_sock_own_family(sp_File *f);
void sp_sock_cmsg_ids(int family, sp_RbVal level, sp_RbVal type, sp_int out[2]);
void sp_sock_cmsg_set_hook(sp_RbVal hook);
extern void *sp_sock_cmsg_proc;
sp_RbVal sp_sock_cmsg_hook(const char *what, sp_RbVal v);
sp_RbVal sp_sock_recvmsg(sp_File *f, sp_int maxdata, sp_int flags, sp_int maxctl, sp_bool rights,
                         sp_bool nonblock, sp_bool exc, sp_bool *wait);
sp_int sp_sock_sendmsg(sp_File *f, const char *data, sp_int flags, const char *sa, sp_PolyArray *ctls,
                       sp_bool nonblock, sp_bool exc, sp_bool *wait);
sp_int sp_sock_level_arg(sp_RbVal v);
sp_int sp_sock_shutdown_arg(sp_RbVal v);
sp_int sp_sock_optname_arg(sp_int level, sp_RbVal v);
sp_int sp_sock_setsockopt(sp_File *f, sp_int level, sp_int opt, sp_int value);
sp_int sp_sock_setsockopt_poly(sp_File *f, sp_int level, sp_int opt, sp_RbVal v);
sp_int sp_sock_setsockopt_option(sp_File *f, sp_RbVal v);
const char *sp_sock_addr_arg(sp_RbVal v);
sp_SockOpt *sp_sock_getsockopt(sp_File *f, sp_int level, sp_int opt);
sp_int sp_sock_listen(sp_File *f, sp_int backlog);
void sp_File_puts(sp_File *f, const char *s);
void sp_File_puts_bin(sp_File *f, const char *s);
void sp_File_print(sp_File *f, const char *s);
sp_int sp_File_flush(sp_File *f);
void sp_io_flush_pending(sp_File *f); /* before a read that bypasses stdio */
void sp_io_flush_std_file(sp_File *f); /* best-effort std-stream drain before child launch */
/* IO.copy_stream on a File: seek once before the first byte (returns the
   count stdio holds), then all n bytes of each chunk, or a raise */
enum { SP_SEEK_WRITE, SP_SEEK_BEFORE_READ, SP_SEEK_AFTER_READ };
size_t sp_io_copy_seek(sp_File *f, int when, int took);
const char *sp_io_copy_read(sp_File *f, size_t max);
sp_int sp_io_copy_write(sp_File *f, const char *s, size_t n);
sp_bool sp_File_eof_p(sp_File *f);
/* IO instance methods riding the underlying fd (#3038). */
sp_int sp_File_readbyte(sp_File *f);
void sp_File_ungetbyte(sp_File *f, sp_int byte);
sp_bool sp_File_binmode_p(sp_File *f);
sp_RbVal sp_File_set_encoding_by_bom(sp_File *f);
void sp_File_set_binmode(sp_File *f);
/* Encoding.default_external is ASCII-8BIT (lib/sp_cold.c) */
extern unsigned char sp_enc_default_ext_bin;
/* Does a read with no length (and getc) answer ASCII-8BIT? */
static inline sp_bool sp_File_reads_binary(sp_File *f) {
  return f->ext_enc ? f->ext_enc == 2 : sp_File_binmode_p(f) || sp_enc_default_ext_bin;
}
/* File.open(path, encoding: e): 1 UTF-8, 2 ASCII-8BIT */
sp_File *sp_File_with_enc(sp_File *f, int e);
sp_File *sp_File_with_enc_val(sp_File *f, sp_RbVal v);
sp_File *sp_File_for_fd_path(sp_int fd, const char *mode, sp_bool autoclose, const char *path);   /* File.new(fd, path:) */
sp_File *sp_File_reopen_io(sp_File *f, sp_File *other);
sp_File *sp_File_dup(sp_File *f, int keep_frozen);
const char *sp_io_fd_mode(int fd);
sp_bool sp_File_close_on_exec_p(sp_File *f);
void sp_File_set_close_on_exec(sp_File *f, sp_bool on);
sp_int sp_File_fcntl(sp_File *f, sp_int cmd, sp_int arg);
void sp_io_set_nonblock(sp_File *f, int on);   /* O_NONBLOCK of the open file, its other flags left as they are */
size_t sp_io_fcntl_len(sp_int cmd);   /* the same for fcntl(2) */
int sp_io_fcntl_buf(sp_File *f, sp_int cmd, char *buf);   /* fcntl(2) with buf; -1 with errno for a failed one */
size_t sp_io_ioctl_len(sp_int req);   /* the bytes ioctl(2) may read or write at the argument of the request */
int sp_io_ioctl(sp_File *f, sp_int req, sp_int n, char *buf);   /* ioctl(2) with buf, or with n where buf is NULL */
sp_int sp_File_pwrite(sp_File *f, const char *s, sp_int off);
sp_int sp_File_pwrite_bin(sp_File *f, const char *s, sp_int off);
sp_int sp_File_pwrite_n(sp_File *f, const char *s, size_t n, sp_int off);
void sp_File_advise(sp_File *f, const char *kind, sp_int off, sp_int len);
void sp_File_close_half(sp_File *f, sp_bool reading);
/* IO.popen without a block (builtins/io_popen.rb): the child a handle's
   close reaps, and the two ends of a pipe that both reads and writes */
sp_File *sp_io_popen_attach(sp_File *f, sp_int pid);
sp_RbVal sp_io_popen_pid(sp_File *f);
void sp_io_popen_duplex_pair(int fds[2]);
sp_File *sp_io_popen_duplex_end(int fds[2], int i);
sp_File *sp_File_reopen(sp_File *f, const char *path, const char *mode);
sp_int sp_File_seek(sp_File *f, sp_int off, sp_int whence); /* #seek -- whence: 0=SET 1=CUR 2=END, or the system's SEEK_DATA / SEEK_HOLE */
sp_int sp_File_seek_const(int hole);   /* IO::SEEK_DATA (0), SEEK_HOLE (1): lib/sp_cold.c */
int sp_File_seek_defined(int hole);
sp_int sp_File_tell(sp_File *f);       /* #tell / #pos -- ftello, -1 on closed */
sp_int sp_File_rewind(sp_File *f);     /* #rewind */
sp_bool sp_File_tty_p(sp_File *f);     /* #tty? / #isatty -- isatty(fileno) */
sp_int sp_File_fileno(sp_File *f);     /* #fileno */
sp_IntArray *sp_File_winsize(sp_File *f); /* #winsize -> [rows, cols] (ioctl, or [0,0]) */
sp_int sp_File_tty_mode(sp_File *f, sp_int kind);   /* IO#raw (1) / IO#noecho (2) / IO#cooked (3): set, answer the saved slot */
sp_int sp_File_tty_mode_opts(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime);   /* ... raw(intr:, min:, time: in seconds) */
sp_int sp_File_tty_mode_ds(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime_ds);   /* ... raw(intr:, min:, time in tenths) */
sp_int sp_File_tty_set(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime);   /* raw! / cooked!: the mode set, no slot kept */
sp_int sp_File_tty_set_ds(sp_File *f, sp_int kind, sp_int intr, sp_int vmin, sp_int vtime_ds);   /* ... time in tenths */
sp_int sp_File_tty_restore(sp_File *f, sp_int slot); /* ... and back */
sp_int sp_io_console_echo_p(sp_int fd);            /* io/console's echo? on a descriptor */
sp_int sp_io_console_echo_set(sp_int fd, sp_int on); /* ... echo= */
sp_int sp_io_console_flush(sp_int fd, sp_int which); /* ... iflush (0), oflush (1), ioflush (2) */
sp_IntArray *sp_File_set_winsize(sp_File *f, sp_IntArray *size); /* #winsize= [rows, cols(, xpx, ypx)] (ioctl; Errno on a non-tty) */

/* STDOUT / STDERR as shared IO handles wrapping the C stdout/stderr streams.
   The handle is a function-local static (stdout/stderr are not constant
   initializers) and is never closed. */
sp_File *sp_io_stdout(void);
sp_File *sp_io_stderr(void);
sp_File *sp_io_stdin(void);
sp_File *sp_io_argf(FILE *fp);
sp_File *sp_io_console(void);   /* IO.console: the controlling terminal, or NULL */

/* File metadata predicates (libc/WinAPI only; defined in sp_io.c). */
sp_bool sp_file_directory(const char *path);
sp_bool sp_file_file(const char *path);
sp_bool sp_file_exist(const char *path);
sp_bool sp_file_symlink(const char *path);
sp_bool sp_file_owned(const char *path);
sp_bool sp_file_grpowned(const char *path);
sp_bool sp_file_setuid(const char *path);
sp_bool sp_file_setgid(const char *path);
sp_bool sp_file_sticky(const char *path);
sp_bool sp_file_socket(const char *path);
sp_bool sp_file_blockdev(const char *path);
sp_bool sp_file_chardev(const char *path);
sp_oint sp_file_world_readable(const char *path);
sp_oint sp_file_world_writable(const char *path);
sp_int sp_file_do_symlink(const char *oldp, const char *newp);
sp_int sp_file_do_link(const char *oldp, const char *newp);
sp_int sp_file_umask(sp_int mask, int have_arg);
sp_int sp_file_mkfifo(const char *path, sp_int mode);
sp_int sp_file_utime_ns(int64_t asec, int32_t ansec, int64_t msec, int32_t mnsec, const char *path);
sp_int sp_file_lutime_ns(int64_t asec, int32_t ansec, int64_t msec, int32_t mnsec, const char *path);
const char *sp_file_readlink(const char *path);  /* defined in sp_cold.c */
void sp_file_delete(const char *path);
void sp_file_rename(const char *from, const char *to);
/* A filesystem call that failed raises the Errno:: class CRuby raises for the
   errno, with CRuby's message shape "<strerror> @ <op> - <path>". op is the
   label after the @: for the File and Dir class methods it is CRuby's own
   entry-point name (dir_s_mkdir, apply2files, rb_file_s_rename ...), so a
   program matching on the text reads the same words; the socket calls and
   the older File sites (readlink, symlink, mkfifo ...) pass the syscall's
   name. An errno with no class here raises SystemCallError. */
SP_NORETURN void sp_file_raise_errno(const char *op, const char *path);
/* rb_syserr_fail_path: the errno's class with "<strerror> @ <func> -
   <path>" for a File, the bare strerror for a pipe, a socket or an IO.new
   descriptor, as CRuby words it (IO#pread, read_nonblock, write_nonblock) */
SP_NORETURN void sp_io_raise_path_errno(sp_File *f, const char *func);
/* What IO#pread checks before its pread(2), in CRuby's order: a length of 0
   answers "" before anything else, even on a closed handle; then a closed
   handle is IOError "closed stream", and one whose mode does not read (a
   "w" or "a" mode without "+": a File opened to write, a pipe's write end,
   STDOUT) IOError "not opened for reading". pread(2) on such a handle fails
   with EBADF, which CRuby never shows. A negative length takes the checks
   too and then reads 0 bytes: "" on a readable handle, where CRuby raises
   ArgumentError first. The output-buffer form (`outbuf`) takes no
   shortcut at length 0, whose "" would empty the buffer in every case: it
   goes on to the checks and the syscall, so a bad offset, a write-only or
   a closed handle raises and leaves the buffer as it was, and a good
   offset answers "", which its caller writes over the buffer. CRuby
   answers the buffer unchanged in each case. */
void sp_pread_check(sp_File *f, sp_int len, sp_bool outbuf);
/* Reject nil and embedded NUL before passing a path to a syscall.
   The multi-path File.delete checks every path first. */
void sp_file_path_nil(const char *path);
void sp_file_path_check(const char *path);

#include <dirent.h>
/* Dir handle (Dir.open / Dir.each_child ...): ops live in lib/sp_cold.c. */
typedef struct { DIR *dp; const char *path; } sp_Dir;
/* The Dir counterpart of SP_IO_OPEN: reading or positioning a closed handle
   is IOError "closed directory" in CRuby; #close, #path and #inspect work. */
SP_NORETURN SP_COLD void sp_dir_raise_closed(void);
#define SP_DIR_OPEN(d) do { if (!(d) || !(d)->dp) sp_dir_raise_closed(); } while (0)

/* Object's to_s and <=> on the handle (sp_cold.c), declared here with the
   struct because the poly to_s and spaceship in spinel_rt.h call them. */
const char *sp_Dir_to_s(sp_Dir *d);
sp_RbVal sp_Dir_cmp(sp_Dir *d, sp_RbVal other);
/* and the boxed count/include? there read the handle through these */
const char *sp_Dir_read(sp_Dir *d);
sp_Dir *sp_Dir_rewind(sp_Dir *d);

/* ---- sp_io_pipe/sysopen relocated from spinel_rt.h (0 optcarrot uses). ---- */
sp_PolyArray *sp_io_pipe(void);
sp_int sp_io_sysopen(const char *path, sp_int flags, sp_int perm);

/* IO.select accepts anything that answers #to_io, which is how CRuby lets a
   wrapper -- a protocol object holding a socket -- be waited on. The runtime
   cannot dispatch a user method itself, so codegen emits the cls_id switch and
   main() installs it here, the same shape as sp_user_exc_parent_fn and the
   sp_json_*_fn hooks. NULL when the program defines no #to_io, which is when
   an element that is not an IO is the TypeError it always was. */
extern sp_File *(*sp_user_to_io_hook)(sp_RbVal);
/* The write of an object of the program's stored into $stdout or $stderr,
   which Kernel#puts and Kernel#print reach through it (sp_poly_puts_to):
   the generated sp_user_write_dispatch calls the class's write with argv
   (a line and its newline, or print's one argument), one call per
   argument to a write of one parameter, as CRuby's rb_io_writev hands
   them to a write whose arity is 1, and one call of them all to any other.
   FALSE when the object's class has no write the table can call. NULL
   when the program stores no such object. */
extern sp_bool (*sp_user_write_hook)(sp_RbVal recv, int argc, sp_RbVal *argv);
/* Is cls_id a class whose write the program defines below a native one
   with a write (a StringIO subclass's own): its puts, print and << go
   through that write (sp_user_write_hook), as CRuby's StringIO's do. NULL
   when the program has no such class. */
extern sp_bool (*sp_native_write_through)(sp_int cls_id);

#endif
