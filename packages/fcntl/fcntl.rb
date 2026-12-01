# Spinel bundled `fcntl` -- a carried-C spin package (Path B).
#
# CRuby's Fcntl module: the constants for IO#fcntl and the open flags, each
# the platform's value from <fcntl.h> (sp_fcntl.c, linked only when
# `require "fcntl"` appears). A constant the platform does not have is left
# undefined, as CRuby's ext/fcntl leaves it (F_GETPIPE_SZ is Linux's,
# F_DUP2FD and F_PREALLOCATE are BSD's and macOS's).
module Fcntl
  module Native
    native_lib "fcntl"
    native_obj "packages/fcntl/sp_fcntl.o"
    native_func :const, [:string], :int, "sp_fcntl_const"
  end

  VERSION = "1.3.0"
  v = Native.const("F_DUPFD"); F_DUPFD = v if v >= 0
  v = Native.const("F_GETFD"); F_GETFD = v if v >= 0
  v = Native.const("F_GETLK"); F_GETLK = v if v >= 0
  v = Native.const("F_SETFD"); F_SETFD = v if v >= 0
  v = Native.const("F_GETFL"); F_GETFL = v if v >= 0
  v = Native.const("F_SETFL"); F_SETFL = v if v >= 0
  v = Native.const("F_SETLK"); F_SETLK = v if v >= 0
  v = Native.const("F_SETLKW"); F_SETLKW = v if v >= 0
  v = Native.const("FD_CLOEXEC"); FD_CLOEXEC = v if v >= 0
  v = Native.const("F_RDLCK"); F_RDLCK = v if v >= 0
  v = Native.const("F_UNLCK"); F_UNLCK = v if v >= 0
  v = Native.const("F_WRLCK"); F_WRLCK = v if v >= 0
  v = Native.const("F_DUP2FD"); F_DUP2FD = v if v >= 0
  v = Native.const("F_PREALLOCATE"); F_PREALLOCATE = v if v >= 0
  v = Native.const("F_GETPIPE_SZ"); F_GETPIPE_SZ = v if v >= 0
  v = Native.const("F_SETPIPE_SZ"); F_SETPIPE_SZ = v if v >= 0
  v = Native.const("O_CREAT"); O_CREAT = v if v >= 0
  v = Native.const("O_EXCL"); O_EXCL = v if v >= 0
  v = Native.const("O_NOCTTY"); O_NOCTTY = v if v >= 0
  v = Native.const("O_TRUNC"); O_TRUNC = v if v >= 0
  v = Native.const("O_APPEND"); O_APPEND = v if v >= 0
  v = Native.const("O_NONBLOCK"); O_NONBLOCK = v if v >= 0
  v = Native.const("O_NDELAY"); O_NDELAY = v if v >= 0
  v = Native.const("O_RDONLY"); O_RDONLY = v if v >= 0
  v = Native.const("O_RDWR"); O_RDWR = v if v >= 0
  v = Native.const("O_WRONLY"); O_WRONLY = v if v >= 0
  v = Native.const("O_ACCMODE"); O_ACCMODE = v if v >= 0
end
