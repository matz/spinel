# Spinel bundled `etc` -- a carried-C spin package (Path B).
#
# The part of CRuby's Etc that a shell needs: the login name, a user or a
# group by name or by id, and a walk over the two databases. The C
# (sp_etc.c, linked only when `require "etc"` appears) reads an entry with
# getpwnam(3) and its kin and hands it over as one String, the fields
# separated by a unit separator and, for a walk, the entries by a record
# separator; the Struct is built here. A group's members cross as one
# field, joined by commas, as a name holds none.
#
# uname, sysconf and confstr are POSIX's: on Windows and wasm32-wasi they
# raise NotImplementedError, and the SC_, CS_ and PC_ constants are not
# defined there. IO#pathconf, which ext/etc adds to IO, is not here.
module Etc
  module Native
    native_lib "etc"
    native_obj "packages/etc/sp_etc.o"
    native_func :getlogin,   [],        :nstring, "sp_etc_getlogin"
    native_func :getpwnam,   [:string], :nstring, "sp_etc_getpwnam"
    native_func :getpwuid,   [:int],    :nstring, "sp_etc_getpwuid"
    native_func :getgrnam,   [:string], :nstring, "sp_etc_getgrnam"
    native_func :getgrgid,   [:int],    :nstring, "sp_etc_getgrgid"
    native_func :nprocessors, [],       :int,     "sp_etc_nprocessors"
    native_func :getpwent,   [],        :nstring, "sp_etc_getpwent"
    native_func :setpwent,   [],        :void,    "sp_etc_setpwent"
    native_func :endpwent,   [],        :void,    "sp_etc_endpwent"
    native_func :getgrent,   [],        :nstring, "sp_etc_getgrent"
    native_func :setgrent,   [],        :void,    "sp_etc_setgrent"
    native_func :endgrent,   [],        :void,    "sp_etc_endgrent"
    native_func :const,      [:string], :int,     "sp_etc_const"
    native_func :uname,      [],        :nstring, "sp_etc_uname"
    native_func :sysconf,    [:int],    :int,     "sp_etc_sysconf"
    native_func :confstr,    [:int],    :nstring, "sp_etc_confstr"
    native_func :errno,      [],        :int,     "sp_etc_errno"
    native_func :sysconfdir, [],        :string,  "sp_etc_sysconfdir"
    native_func :systmpdir,  [],        :string,  "sp_etc_systmpdir"
  end

  # The portable members of CRuby's structs. CRuby adds change, uclass
  # and expire on a BSD; a program that reads those is not portable in
  # CRuby either.
  Passwd = Struct.new(:name, :passwd, :uid, :gid, :gecos, :dir, :shell)
  Group = Struct.new(:name, :passwd, :gid, :mem)

  # The system configuration variables for sysconf, confstr and
  # IO#pathconf, each the platform's value from <unistd.h>; one the
  # platform lacks is left undefined, as CRuby's ext/etc leaves it.
  v = Native.const("SC_AIO_LISTIO_MAX"); SC_AIO_LISTIO_MAX = v if v >= 0
  v = Native.const("SC_AIO_MAX"); SC_AIO_MAX = v if v >= 0
  v = Native.const("SC_AIO_PRIO_DELTA_MAX"); SC_AIO_PRIO_DELTA_MAX = v if v >= 0
  v = Native.const("SC_ARG_MAX"); SC_ARG_MAX = v if v >= 0
  v = Native.const("SC_ATEXIT_MAX"); SC_ATEXIT_MAX = v if v >= 0
  v = Native.const("SC_BC_BASE_MAX"); SC_BC_BASE_MAX = v if v >= 0
  v = Native.const("SC_BC_DIM_MAX"); SC_BC_DIM_MAX = v if v >= 0
  v = Native.const("SC_BC_SCALE_MAX"); SC_BC_SCALE_MAX = v if v >= 0
  v = Native.const("SC_BC_STRING_MAX"); SC_BC_STRING_MAX = v if v >= 0
  v = Native.const("SC_CHILD_MAX"); SC_CHILD_MAX = v if v >= 0
  v = Native.const("SC_CLK_TCK"); SC_CLK_TCK = v if v >= 0
  v = Native.const("SC_COLL_WEIGHTS_MAX"); SC_COLL_WEIGHTS_MAX = v if v >= 0
  v = Native.const("SC_DELAYTIMER_MAX"); SC_DELAYTIMER_MAX = v if v >= 0
  v = Native.const("SC_EXPR_NEST_MAX"); SC_EXPR_NEST_MAX = v if v >= 0
  v = Native.const("SC_HOST_NAME_MAX"); SC_HOST_NAME_MAX = v if v >= 0
  v = Native.const("SC_IOV_MAX"); SC_IOV_MAX = v if v >= 0
  v = Native.const("SC_LINE_MAX"); SC_LINE_MAX = v if v >= 0
  v = Native.const("SC_LOGIN_NAME_MAX"); SC_LOGIN_NAME_MAX = v if v >= 0
  v = Native.const("SC_NGROUPS_MAX"); SC_NGROUPS_MAX = v if v >= 0
  v = Native.const("SC_GETGR_R_SIZE_MAX"); SC_GETGR_R_SIZE_MAX = v if v >= 0
  v = Native.const("SC_GETPW_R_SIZE_MAX"); SC_GETPW_R_SIZE_MAX = v if v >= 0
  v = Native.const("SC_MQ_OPEN_MAX"); SC_MQ_OPEN_MAX = v if v >= 0
  v = Native.const("SC_MQ_PRIO_MAX"); SC_MQ_PRIO_MAX = v if v >= 0
  v = Native.const("SC_OPEN_MAX"); SC_OPEN_MAX = v if v >= 0
  v = Native.const("SC_ADVISORY_INFO"); SC_ADVISORY_INFO = v if v >= 0
  v = Native.const("SC_BARRIERS"); SC_BARRIERS = v if v >= 0
  v = Native.const("SC_ASYNCHRONOUS_IO"); SC_ASYNCHRONOUS_IO = v if v >= 0
  v = Native.const("SC_CLOCK_SELECTION"); SC_CLOCK_SELECTION = v if v >= 0
  v = Native.const("SC_CPUTIME"); SC_CPUTIME = v if v >= 0
  v = Native.const("SC_FSYNC"); SC_FSYNC = v if v >= 0
  v = Native.const("SC_IPV6"); SC_IPV6 = v if v >= 0
  v = Native.const("SC_JOB_CONTROL"); SC_JOB_CONTROL = v if v >= 0
  v = Native.const("SC_MAPPED_FILES"); SC_MAPPED_FILES = v if v >= 0
  v = Native.const("SC_MEMLOCK"); SC_MEMLOCK = v if v >= 0
  v = Native.const("SC_MEMLOCK_RANGE"); SC_MEMLOCK_RANGE = v if v >= 0
  v = Native.const("SC_MEMORY_PROTECTION"); SC_MEMORY_PROTECTION = v if v >= 0
  v = Native.const("SC_MESSAGE_PASSING"); SC_MESSAGE_PASSING = v if v >= 0
  v = Native.const("SC_MONOTONIC_CLOCK"); SC_MONOTONIC_CLOCK = v if v >= 0
  v = Native.const("SC_PRIORITIZED_IO"); SC_PRIORITIZED_IO = v if v >= 0
  v = Native.const("SC_PRIORITY_SCHEDULING"); SC_PRIORITY_SCHEDULING = v if v >= 0
  v = Native.const("SC_RAW_SOCKETS"); SC_RAW_SOCKETS = v if v >= 0
  v = Native.const("SC_READER_WRITER_LOCKS"); SC_READER_WRITER_LOCKS = v if v >= 0
  v = Native.const("SC_REALTIME_SIGNALS"); SC_REALTIME_SIGNALS = v if v >= 0
  v = Native.const("SC_REGEXP"); SC_REGEXP = v if v >= 0
  v = Native.const("SC_SAVED_IDS"); SC_SAVED_IDS = v if v >= 0
  v = Native.const("SC_SEMAPHORES"); SC_SEMAPHORES = v if v >= 0
  v = Native.const("SC_SHARED_MEMORY_OBJECTS"); SC_SHARED_MEMORY_OBJECTS = v if v >= 0
  v = Native.const("SC_SHELL"); SC_SHELL = v if v >= 0
  v = Native.const("SC_SPAWN"); SC_SPAWN = v if v >= 0
  v = Native.const("SC_SPIN_LOCKS"); SC_SPIN_LOCKS = v if v >= 0
  v = Native.const("SC_SPORADIC_SERVER"); SC_SPORADIC_SERVER = v if v >= 0
  v = Native.const("SC_SS_REPL_MAX"); SC_SS_REPL_MAX = v if v >= 0
  v = Native.const("SC_SYNCHRONIZED_IO"); SC_SYNCHRONIZED_IO = v if v >= 0
  v = Native.const("SC_THREAD_ATTR_STACKADDR"); SC_THREAD_ATTR_STACKADDR = v if v >= 0
  v = Native.const("SC_THREAD_ATTR_STACKSIZE"); SC_THREAD_ATTR_STACKSIZE = v if v >= 0
  v = Native.const("SC_THREAD_CPUTIME"); SC_THREAD_CPUTIME = v if v >= 0
  v = Native.const("SC_THREAD_PRIO_INHERIT"); SC_THREAD_PRIO_INHERIT = v if v >= 0
  v = Native.const("SC_THREAD_PRIO_PROTECT"); SC_THREAD_PRIO_PROTECT = v if v >= 0
  v = Native.const("SC_THREAD_PRIORITY_SCHEDULING"); SC_THREAD_PRIORITY_SCHEDULING = v if v >= 0
  v = Native.const("SC_THREAD_PROCESS_SHARED"); SC_THREAD_PROCESS_SHARED = v if v >= 0
  v = Native.const("SC_THREAD_ROBUST_PRIO_INHERIT"); SC_THREAD_ROBUST_PRIO_INHERIT = v if v >= 0
  v = Native.const("SC_THREAD_ROBUST_PRIO_PROTECT"); SC_THREAD_ROBUST_PRIO_PROTECT = v if v >= 0
  v = Native.const("SC_THREAD_SAFE_FUNCTIONS"); SC_THREAD_SAFE_FUNCTIONS = v if v >= 0
  v = Native.const("SC_THREAD_SPORADIC_SERVER"); SC_THREAD_SPORADIC_SERVER = v if v >= 0
  v = Native.const("SC_THREADS"); SC_THREADS = v if v >= 0
  v = Native.const("SC_TIMEOUTS"); SC_TIMEOUTS = v if v >= 0
  v = Native.const("SC_TIMERS"); SC_TIMERS = v if v >= 0
  v = Native.const("SC_TRACE"); SC_TRACE = v if v >= 0
  v = Native.const("SC_TRACE_EVENT_FILTER"); SC_TRACE_EVENT_FILTER = v if v >= 0
  v = Native.const("SC_TRACE_EVENT_NAME_MAX"); SC_TRACE_EVENT_NAME_MAX = v if v >= 0
  v = Native.const("SC_TRACE_INHERIT"); SC_TRACE_INHERIT = v if v >= 0
  v = Native.const("SC_TRACE_LOG"); SC_TRACE_LOG = v if v >= 0
  v = Native.const("SC_TRACE_NAME_MAX"); SC_TRACE_NAME_MAX = v if v >= 0
  v = Native.const("SC_TRACE_SYS_MAX"); SC_TRACE_SYS_MAX = v if v >= 0
  v = Native.const("SC_TRACE_USER_EVENT_MAX"); SC_TRACE_USER_EVENT_MAX = v if v >= 0
  v = Native.const("SC_TYPED_MEMORY_OBJECTS"); SC_TYPED_MEMORY_OBJECTS = v if v >= 0
  v = Native.const("SC_VERSION"); SC_VERSION = v if v >= 0
  v = Native.const("SC_V7_ILP32_OFF32"); SC_V7_ILP32_OFF32 = v if v >= 0
  v = Native.const("SC_V7_ILP32_OFFBIG"); SC_V7_ILP32_OFFBIG = v if v >= 0
  v = Native.const("SC_V7_LP64_OFF64"); SC_V7_LP64_OFF64 = v if v >= 0
  v = Native.const("SC_V7_LPBIG_OFFBIG"); SC_V7_LPBIG_OFFBIG = v if v >= 0
  v = Native.const("SC_V6_ILP32_OFF32"); SC_V6_ILP32_OFF32 = v if v >= 0
  v = Native.const("SC_V6_ILP32_OFFBIG"); SC_V6_ILP32_OFFBIG = v if v >= 0
  v = Native.const("SC_V6_LP64_OFF64"); SC_V6_LP64_OFF64 = v if v >= 0
  v = Native.const("SC_V6_LPBIG_OFFBIG"); SC_V6_LPBIG_OFFBIG = v if v >= 0
  v = Native.const("SC_2_C_BIND"); SC_2_C_BIND = v if v >= 0
  v = Native.const("SC_2_C_DEV"); SC_2_C_DEV = v if v >= 0
  v = Native.const("SC_2_CHAR_TERM"); SC_2_CHAR_TERM = v if v >= 0
  v = Native.const("SC_2_FORT_DEV"); SC_2_FORT_DEV = v if v >= 0
  v = Native.const("SC_2_FORT_RUN"); SC_2_FORT_RUN = v if v >= 0
  v = Native.const("SC_2_LOCALEDEF"); SC_2_LOCALEDEF = v if v >= 0
  v = Native.const("SC_2_PBS"); SC_2_PBS = v if v >= 0
  v = Native.const("SC_2_PBS_ACCOUNTING"); SC_2_PBS_ACCOUNTING = v if v >= 0
  v = Native.const("SC_2_PBS_CHECKPOINT"); SC_2_PBS_CHECKPOINT = v if v >= 0
  v = Native.const("SC_2_PBS_LOCATE"); SC_2_PBS_LOCATE = v if v >= 0
  v = Native.const("SC_2_PBS_MESSAGE"); SC_2_PBS_MESSAGE = v if v >= 0
  v = Native.const("SC_2_PBS_TRACK"); SC_2_PBS_TRACK = v if v >= 0
  v = Native.const("SC_2_SW_DEV"); SC_2_SW_DEV = v if v >= 0
  v = Native.const("SC_2_UPE"); SC_2_UPE = v if v >= 0
  v = Native.const("SC_2_VERSION"); SC_2_VERSION = v if v >= 0
  v = Native.const("SC_PAGE_SIZE"); SC_PAGE_SIZE = v if v >= 0
  v = Native.const("SC_PAGESIZE"); SC_PAGESIZE = v if v >= 0
  v = Native.const("SC_THREAD_DESTRUCTOR_ITERATIONS"); SC_THREAD_DESTRUCTOR_ITERATIONS = v if v >= 0
  v = Native.const("SC_THREAD_KEYS_MAX"); SC_THREAD_KEYS_MAX = v if v >= 0
  v = Native.const("SC_THREAD_STACK_MIN"); SC_THREAD_STACK_MIN = v if v >= 0
  v = Native.const("SC_THREAD_THREADS_MAX"); SC_THREAD_THREADS_MAX = v if v >= 0
  v = Native.const("SC_RE_DUP_MAX"); SC_RE_DUP_MAX = v if v >= 0
  v = Native.const("SC_RTSIG_MAX"); SC_RTSIG_MAX = v if v >= 0
  v = Native.const("SC_SEM_NSEMS_MAX"); SC_SEM_NSEMS_MAX = v if v >= 0
  v = Native.const("SC_SEM_VALUE_MAX"); SC_SEM_VALUE_MAX = v if v >= 0
  v = Native.const("SC_SIGQUEUE_MAX"); SC_SIGQUEUE_MAX = v if v >= 0
  v = Native.const("SC_STREAM_MAX"); SC_STREAM_MAX = v if v >= 0
  v = Native.const("SC_SYMLOOP_MAX"); SC_SYMLOOP_MAX = v if v >= 0
  v = Native.const("SC_TIMER_MAX"); SC_TIMER_MAX = v if v >= 0
  v = Native.const("SC_TTY_NAME_MAX"); SC_TTY_NAME_MAX = v if v >= 0
  v = Native.const("SC_TZNAME_MAX"); SC_TZNAME_MAX = v if v >= 0
  v = Native.const("SC_XOPEN_CRYPT"); SC_XOPEN_CRYPT = v if v >= 0
  v = Native.const("SC_XOPEN_ENH_I18N"); SC_XOPEN_ENH_I18N = v if v >= 0
  v = Native.const("SC_XOPEN_REALTIME"); SC_XOPEN_REALTIME = v if v >= 0
  v = Native.const("SC_XOPEN_REALTIME_THREADS"); SC_XOPEN_REALTIME_THREADS = v if v >= 0
  v = Native.const("SC_XOPEN_SHM"); SC_XOPEN_SHM = v if v >= 0
  v = Native.const("SC_XOPEN_STREAMS"); SC_XOPEN_STREAMS = v if v >= 0
  v = Native.const("SC_XOPEN_UNIX"); SC_XOPEN_UNIX = v if v >= 0
  v = Native.const("SC_XOPEN_UUCP"); SC_XOPEN_UUCP = v if v >= 0
  v = Native.const("SC_XOPEN_VERSION"); SC_XOPEN_VERSION = v if v >= 0
  v = Native.const("SC_PHYS_PAGES"); SC_PHYS_PAGES = v if v >= 0
  v = Native.const("SC_AVPHYS_PAGES"); SC_AVPHYS_PAGES = v if v >= 0
  v = Native.const("SC_NPROCESSORS_CONF"); SC_NPROCESSORS_CONF = v if v >= 0
  v = Native.const("SC_NPROCESSORS_ONLN"); SC_NPROCESSORS_ONLN = v if v >= 0
  v = Native.const("SC_CPUSET_SIZE"); SC_CPUSET_SIZE = v if v >= 0
  v = Native.const("CS_PATH"); CS_PATH = v if v >= 0
  v = Native.const("CS_POSIX_V7_ILP32_OFF32_CFLAGS"); CS_POSIX_V7_ILP32_OFF32_CFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V7_ILP32_OFF32_LDFLAGS"); CS_POSIX_V7_ILP32_OFF32_LDFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V7_ILP32_OFF32_LIBS"); CS_POSIX_V7_ILP32_OFF32_LIBS = v if v >= 0
  v = Native.const("CS_POSIX_V7_ILP32_OFFBIG_CFLAGS"); CS_POSIX_V7_ILP32_OFFBIG_CFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V7_ILP32_OFFBIG_LDFLAGS"); CS_POSIX_V7_ILP32_OFFBIG_LDFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V7_ILP32_OFFBIG_LIBS"); CS_POSIX_V7_ILP32_OFFBIG_LIBS = v if v >= 0
  v = Native.const("CS_POSIX_V7_LP64_OFF64_CFLAGS"); CS_POSIX_V7_LP64_OFF64_CFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V7_LP64_OFF64_LDFLAGS"); CS_POSIX_V7_LP64_OFF64_LDFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V7_LP64_OFF64_LIBS"); CS_POSIX_V7_LP64_OFF64_LIBS = v if v >= 0
  v = Native.const("CS_POSIX_V7_LPBIG_OFFBIG_CFLAGS"); CS_POSIX_V7_LPBIG_OFFBIG_CFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V7_LPBIG_OFFBIG_LDFLAGS"); CS_POSIX_V7_LPBIG_OFFBIG_LDFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V7_LPBIG_OFFBIG_LIBS"); CS_POSIX_V7_LPBIG_OFFBIG_LIBS = v if v >= 0
  v = Native.const("CS_POSIX_V7_THREADS_CFLAGS"); CS_POSIX_V7_THREADS_CFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V7_THREADS_LDFLAGS"); CS_POSIX_V7_THREADS_LDFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V7_WIDTH_RESTRICTED_ENVS"); CS_POSIX_V7_WIDTH_RESTRICTED_ENVS = v if v >= 0
  v = Native.const("CS_V7_ENV"); CS_V7_ENV = v if v >= 0
  v = Native.const("CS_POSIX_V6_ILP32_OFF32_CFLAGS"); CS_POSIX_V6_ILP32_OFF32_CFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V6_ILP32_OFF32_LDFLAGS"); CS_POSIX_V6_ILP32_OFF32_LDFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V6_ILP32_OFF32_LIBS"); CS_POSIX_V6_ILP32_OFF32_LIBS = v if v >= 0
  v = Native.const("CS_POSIX_V6_ILP32_OFFBIG_CFLAGS"); CS_POSIX_V6_ILP32_OFFBIG_CFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V6_ILP32_OFFBIG_LDFLAGS"); CS_POSIX_V6_ILP32_OFFBIG_LDFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V6_ILP32_OFFBIG_LIBS"); CS_POSIX_V6_ILP32_OFFBIG_LIBS = v if v >= 0
  v = Native.const("CS_POSIX_V6_LP64_OFF64_CFLAGS"); CS_POSIX_V6_LP64_OFF64_CFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V6_LP64_OFF64_LDFLAGS"); CS_POSIX_V6_LP64_OFF64_LDFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V6_LP64_OFF64_LIBS"); CS_POSIX_V6_LP64_OFF64_LIBS = v if v >= 0
  v = Native.const("CS_POSIX_V6_LPBIG_OFFBIG_CFLAGS"); CS_POSIX_V6_LPBIG_OFFBIG_CFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V6_LPBIG_OFFBIG_LDFLAGS"); CS_POSIX_V6_LPBIG_OFFBIG_LDFLAGS = v if v >= 0
  v = Native.const("CS_POSIX_V6_LPBIG_OFFBIG_LIBS"); CS_POSIX_V6_LPBIG_OFFBIG_LIBS = v if v >= 0
  v = Native.const("CS_POSIX_V6_WIDTH_RESTRICTED_ENVS"); CS_POSIX_V6_WIDTH_RESTRICTED_ENVS = v if v >= 0
  v = Native.const("CS_V6_ENV"); CS_V6_ENV = v if v >= 0
  v = Native.const("CS_GNU_LIBC_VERSION"); CS_GNU_LIBC_VERSION = v if v >= 0
  v = Native.const("CS_GNU_LIBPTHREAD_VERSION"); CS_GNU_LIBPTHREAD_VERSION = v if v >= 0
  v = Native.const("PC_FILESIZEBITS"); PC_FILESIZEBITS = v if v >= 0
  v = Native.const("PC_LINK_MAX"); PC_LINK_MAX = v if v >= 0
  v = Native.const("PC_MAX_CANON"); PC_MAX_CANON = v if v >= 0
  v = Native.const("PC_MAX_INPUT"); PC_MAX_INPUT = v if v >= 0
  v = Native.const("PC_NAME_MAX"); PC_NAME_MAX = v if v >= 0
  v = Native.const("PC_PATH_MAX"); PC_PATH_MAX = v if v >= 0
  v = Native.const("PC_PIPE_BUF"); PC_PIPE_BUF = v if v >= 0
  v = Native.const("PC_2_SYMLINKS"); PC_2_SYMLINKS = v if v >= 0
  v = Native.const("PC_ALLOC_SIZE_MIN"); PC_ALLOC_SIZE_MIN = v if v >= 0
  v = Native.const("PC_REC_INCR_XFER_SIZE"); PC_REC_INCR_XFER_SIZE = v if v >= 0
  v = Native.const("PC_REC_MAX_XFER_SIZE"); PC_REC_MAX_XFER_SIZE = v if v >= 0
  v = Native.const("PC_REC_MIN_XFER_SIZE"); PC_REC_MIN_XFER_SIZE = v if v >= 0
  v = Native.const("PC_REC_XFER_ALIGN"); PC_REC_XFER_ALIGN = v if v >= 0
  v = Native.const("PC_SYMLINK_MAX"); PC_SYMLINK_MAX = v if v >= 0
  v = Native.const("PC_CHOWN_RESTRICTED"); PC_CHOWN_RESTRICTED = v if v >= 0
  v = Native.const("PC_NO_TRUNC"); PC_NO_TRUNC = v if v >= 0
  v = Native.const("PC_VDISABLE"); PC_VDISABLE = v if v >= 0
  v = Native.const("PC_ASYNC_IO"); PC_ASYNC_IO = v if v >= 0
  v = Native.const("PC_PRIO_IO"); PC_PRIO_IO = v if v >= 0
  v = Native.const("PC_SYNC_IO"); PC_SYNC_IO = v if v >= 0
  v = Native.const("PC_TIMESTAMP_RESOLUTION"); PC_TIMESTAMP_RESOLUTION = v if v >= 0

  FIELD_SEPARATOR = "\x1f"

  def self.__passwd_of(rec)
    f = rec.split(FIELD_SEPARATOR, -1)
    Passwd.new(f[0], f[1], f[2].to_i, f[3].to_i, f[4], f[5], f[6])
  end

  def self.__group_of(rec)
    f = rec.split(FIELD_SEPARATOR, -1)
    Group.new(f[0], f[1], f[2].to_i, f[3].empty? ? [] : f[3].split(","))
  end

  # The CPUs this process may use: its affinity mask on Linux, else the
  # online CPUs.
  def self.nprocessors
    Native.nprocessors
  end

  # The login name: getlogin(3), else $USER, else nil, as CRuby answers.
  def self.getlogin
    Native.getlogin
  end

  def self.getpwnam(name)
    rec = Native.getpwnam(name)
    raise ArgumentError, "can't find user for #{name}" unless rec
    __passwd_of(rec)
  end

  def self.getpwuid(uid = Process.uid)
    rec = Native.getpwuid(uid)
    raise ArgumentError, "can't find user for #{uid}" unless rec
    __passwd_of(rec)
  end

  def self.getgrnam(name)
    rec = Native.getgrnam(name)
    raise ArgumentError, "can't find group for #{name}" unless rec
    __group_of(rec)
  end

  def self.getgrgid(gid = Process.gid)
    rec = Native.getgrgid(gid)
    raise ArgumentError, "can't find group for #{gid}" unless rec
    __group_of(rec)
  end

  # With a block, each entry of the user database, from the first, and
  # nil. Without one, the next entry of the walk getpwent steps, or nil
  # at its end, as CRuby's. A walk inside another raises RuntimeError,
  # as CRuby's does.
  @passwd_walking = false
  @group_walking = false

  def self.passwd
    return getpwent unless block_given?
    raise RuntimeError, "parallel passwd iteration" if @passwd_walking
    @passwd_walking = true
    begin
      # the live walk getpwent steps, from the first entry, as CRuby's:
      # a getpwent inside the block takes the next entry, and the walk
      # goes on after it
      Native.setpwent
      while (rec = Native.getpwent)
        yield __passwd_of(rec)
      end
    ensure
      Native.endpwent
      @passwd_walking = false
    end
    nil
  end

  # The same for the group database.
  def self.group
    return getgrent unless block_given?
    raise RuntimeError, "parallel group iteration" if @group_walking
    @group_walking = true
    begin
      Native.setgrent
      while (rec = Native.getgrent)
        yield __group_of(rec)
      end
    ensure
      Native.endgrent
      @group_walking = false
    end
    nil
  end

  # One step of the walk over the user database: the next entry, or nil
  # at its end. setpwent starts it again from the first, endpwent ends it.
  def self.getpwent
    rec = Native.getpwent
    rec ? __passwd_of(rec) : nil
  end

  def self.setpwent
    Native.setpwent
    nil
  end

  def self.endpwent
    Native.endpwent
    nil
  end

  # The same walk over the group database.
  def self.getgrent
    rec = Native.getgrent
    rec ? __group_of(rec) : nil
  end

  def self.setgrent
    Native.setgrent
    nil
  end

  def self.endgrent
    Native.endgrent
    nil
  end

  # A variable is a C int, as CRuby's NUM2INT has it.
  def self.__check_int(name)
    raise RangeError, "integer #{name} too big to convert to 'int'" if name > 2147483647
    raise RangeError, "integer #{name} too small to convert to 'int'" if name < -2147483648
  end

  def self.__raise_errno(call)
    e = Native.errno
    raise NotImplementedError, "#{call}() function is unimplemented on this machine" if e == Errno::ENOSYS::Errno
    raise SystemCallError.new(call, e)
  end

  # The system's name, its host's name, the release and version of its
  # kernel and the hardware it runs on, from uname(2).
  def self.uname
    rec = Native.uname
    __raise_errno("uname") unless rec
    f = rec.split(FIELD_SEPARATOR, -1)
    { sysname: f[0], nodename: f[1], release: f[2], version: f[3], machine: f[4] }
  end

  # The value of a system configuration variable (an SC_ constant), or
  # nil when it has no limit.
  def self.sysconf(name)
    __check_int(name)
    v = Native.sysconf(name)
    return v unless v == -1
    return nil if Native.errno == 0
    __raise_errno("sysconf")
  end

  # The value of a string configuration variable (a CS_ constant), or nil
  # when it has none.
  def self.confstr(name)
    __check_int(name)
    s = Native.confstr(name)
    return s if s
    return nil if Native.errno == 0
    __raise_errno("confstr")
  end

  # The system's configuration directory: /etc (the ProgramData folder on
  # Windows). CRuby answers the sysconfdir it was configured with, which
  # is /etc for a system Ruby; a compiled program has no prefix of its own.
  def self.sysconfdir
    Native.sysconfdir
  end

  # The system's temporary directory, whatever $TMPDIR says: /tmp, the
  # per-user one on macOS, the Temp folder of the system root on Windows.
  def self.systmpdir
    Native.systmpdir
  end
end
