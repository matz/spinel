# A bare constant of a reopened builtin class or module, in its bodies, methods
# and blocks, and a constant of the program that comes first.
require "socket"
require "fcntl"
def t(n) = (puts "#{n} #{yield.inspect}" rescue puts "#{n} #{$!.class}")
class Float
  def inf = INFINITY
  def self.inf = INFINITY
  def dig = [DIG, MAX > 1, MIN < 1, EPSILON < 1, NAN.nan?, RADIX, MANT_DIG, MAX_EXP, MIN_EXP, MAX_10_EXP, MIN_10_EXP]
  I = INFINITY
end
class Regexp
  def m = [MULTILINE, IGNORECASE, EXTENDED, FIXEDENCODING, NOENCODING]
  def self.m = MULTILINE
  def blk = [1].map { MULTILINE }
  C = MULTILINE | IGNORECASE
end
class File
  def seps = [SEPARATOR, ALT_SEPARATOR, PATH_SEPARATOR, NULL]
  def self.flags = [RDONLY, WRONLY, RDWR, CREAT, EXCL, TRUNC, APPEND, LOCK_EX, LOCK_NB, FNM_DOTMATCH, SEEK_SET, SEEK_END]
  def self.join_with = ["a", "b"].join(SEPARATOR)
end
class IO
  def self.seeks = [SEEK_SET, SEEK_CUR, SEEK_END, NULL]
end
class Integer
  def big = GCD_LIMIT rescue :none
end
module Process
  def self.mono = CLOCK_MONOTONIC.class
  def self.flags = [WNOHANG.class, RLIMIT_NOFILE.class]
end
class Complex
  def i = I
end
module Math
  def self.pi = [PI, E]
end
module Errno
  def self.n = ENOENT
end
class Socket
  def self.a = [AF_INET.class, SOCK_STREAM.class]
end
module Fcntl
  def self.g = F_GETFL.class
end
class IO
  def nb = WaitReadable
end
t(:finf) { [1.0.inf, Float.inf, Float::I] }
t(:fdig) { 1.0.dig }
t(:re) { [/a/.m, Regexp.m, /a/.blk, Regexp::C] }
t(:fseps) { File.open(__FILE__).seps }
# (the values are the platform's, so each is compared with the path read)
t(:fflags) do
  File.flags == [File::RDONLY, File::WRONLY, File::RDWR, File::CREAT, File::EXCL, File::TRUNC, File::APPEND,
                 File::LOCK_EX, File::LOCK_NB, File::FNM_DOTMATCH, File::SEEK_SET, File::SEEK_END]
end
t(:fjoin) { File.join_with }
t(:io) { IO.seeks }
t(:proc) { [Process.mono, Process.flags] }
t(:cplx) { Complex(1, 2).i }
t(:math) { Math.pi }
t(:errno) { Errno.n }
t(:sock) { Socket.a }
t(:fcntl) { Fcntl.g }
t(:wr) { $stdin.nb }
MAX = 5
class Float
  module Inner
    def self.top = [MAX > 5, EPSILON.class]
  end
  def self.blk = [1].map { MAX > 5 }
end
class Regexp
  EXTENDED_COPY = EXTENDED
  def self.nested
    d = defined?(MULTILINE)
    [d, EXTENDED_COPY, String, Integer]
  end
end
class Integer
  def self.top = MAX
end
class File
  MINE = SEPARATOR + "x"
  def self.mine = [MINE, Stat.class]
end
class String
  def self.sizes = [Float::MAX > MAX, MAX]
end
module Process
  def self.status = Status
end
t(:float_top) { [Float::Inner.top, Float.blk] }
t(:regexp) { Regexp.nested }
t(:integer) { Integer.top }
t(:file) { File.mine }
t(:string) { String.sizes }
t(:status) { Process.status }
module Outer
  class Float
    def self.m = MAX
  end
end
t(:not_builtin) { Outer::Float.m }

# a class_eval block and its kin open no scope for a constant
MAX = 5
MIN = 6
Float.class_eval do
  def self.by_class_eval = MAX
end
Float.module_eval do
  def self.by_module_eval = [MAX, MIN]
end
Float.class_exec do
  def self.by_class_exec = MAX
end
Float.instance_eval do
  def self.by_instance_eval = MAX
end
p Float.by_class_eval, Float.by_module_eval, Float.by_class_exec, Float.by_instance_eval
p Float.class_eval { MAX }, Float.instance_eval { MIN }
p Class.new(StandardError) { def self.z = MAX }.z
class Float
  Float.class_eval do
    def self.inside_the_body = MAX > 1000
  end
end
p Float.inside_the_body

# a constant of the program's own, of a name the system may not have
CLOCK_UPTIME_RAW = 7
AF_CCITT = 8
module Process
  def self.uptime_raw = CLOCK_UPTIME_RAW
end
require "socket"
class Socket
  def self.ccitt = AF_CCITT
end
p Process.uptime_raw == (defined?(Process::CLOCK_UPTIME_RAW) ? Process::CLOCK_UPTIME_RAW : 7)
p Socket.ccitt == (defined?(Socket::AF_CCITT) ? Socket::AF_CCITT : 8)

# and of a name each system has, or of any type: the builtin's own comes first
CLOCK_MONOTONIC = 70
RDONLY = nil
RLIMIT_NOFILE = "mine"
RLIMIT_NICE = "nice"
AF_INET = "inet"
module Process
  def self.monotonic = CLOCK_MONOTONIC
  def self.limits(n = RLIMIT_NOFILE) = [n, RLIMIT_NICE]
  def self.which(x)
    case x
    in RLIMIT_NOFILE if x != 70 then :nofile
    in [RLIMIT_NOFILE, *] | { k: RLIMIT_NOFILE } then :held
    in CLOCK_MONOTONIC | "mine" then :other
    else :none
    end
  end
  def self.when_nofile(x)
    case x
    when RLIMIT_NOFILE then :nofile
    else :none
    end
  end
end
class File
  def self.rdonly = RDONLY
end
class Socket
  def self.inet = AF_INET
end
nofile = Process::RLIMIT_NOFILE
p Process.monotonic == Process::CLOCK_MONOTONIC, File.rdonly, Socket.inet == Socket::AF_INET
p Process.limits == [nofile, defined?(Process::RLIMIT_NICE) ? Process::RLIMIT_NICE : "nice"]
p Process.which(nofile), Process.which([nofile, 1]), Process.which({ k: nofile }), Process.which("mine"), Process.which(70)
p Process.when_nofile(nofile), Process.when_nofile("mine")
