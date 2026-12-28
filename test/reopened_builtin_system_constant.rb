# A bare constant in a reopened builtin, of a name the program also writes at
# the top level: the builtin's own where this system has it, else the
# program's. The values are the system's, so each is compared with the path.
require "socket"
require "fcntl"
CLOCK_MONOTONIC = 71
CLOCK_UPTIME_RAW = 72
RLIMIT_NOFILE = 73
RLIMIT_NICE = 74
WNOHANG = "own"
AF_INET = 75
AF_CCITT = 76
AF_NETLINK = 77
LOCK_EX = 78
SEEK_END = 79
F_GETFL = 80
ENOENT = 81
module Process
  def self.all = [CLOCK_MONOTONIC, CLOCK_UPTIME_RAW, RLIMIT_NOFILE, RLIMIT_NICE, WNOHANG]
  def self.sum = CLOCK_MONOTONIC + 1
  def self.seen = [defined?(CLOCK_MONOTONIC), defined?((CLOCK_MONOTONIC)), defined?(CLOCK_NOT_ANYWHERE)]
  def self.in_block = [1, 2].map { |x| x + RLIMIT_NOFILE }
  KEPT = CLOCK_MONOTONIC
end
class Socket
  def self.all = [AF_INET, AF_CCITT, AF_NETLINK]
end
class File
  def self.all = [LOCK_EX, SEEK_END]
  def self.pick(x) = case x when LOCK_EX then :lock else :other end
end
module Fcntl
  def self.one = F_GETFL
end
module Errno
  def self.one = ENOENT
end
p Process.all == [Process::CLOCK_MONOTONIC,
                  defined?(Process::CLOCK_UPTIME_RAW) ? Process::CLOCK_UPTIME_RAW : 72,
                  Process::RLIMIT_NOFILE,
                  defined?(Process::RLIMIT_NICE) ? Process::RLIMIT_NICE : 74,
                  Process::WNOHANG]
p Process.sum == Process::CLOCK_MONOTONIC + 1, Process.seen
p Process.in_block == [1 + Process::RLIMIT_NOFILE, 2 + Process::RLIMIT_NOFILE]
p Process::KEPT == Process::CLOCK_MONOTONIC
p Socket.all == [Socket::AF_INET,
                 defined?(Socket::AF_CCITT) ? Socket::AF_CCITT : 76,
                 defined?(Socket::AF_NETLINK) ? Socket::AF_NETLINK : 77]
p File.all == [File::LOCK_EX, File::SEEK_END]
p File.pick(File::LOCK_EX), File.pick(78)
p Fcntl.one == Fcntl::F_GETFL, Errno.one
# outside the builtin, and in a class of its own, the program's
class Other
  def self.all = [CLOCK_MONOTONIC, AF_INET, LOCK_EX]
end
p CLOCK_MONOTONIC, Other.all
# one the program writes in the builtin itself comes first
module Process
  module Inner
    WNOHANG = :inner
    def self.one = WNOHANG
  end
end
p Process::Inner.one
# in a pattern, with and without a guard, in a branch's or a rescue's body, and of a name the system lacks
module Process
  def self.guarded(x)
    case x
    in RLIMIT_NOFILE if x then :nofile
    in RLIMIT_NICE unless x.nil? then :nice
    in [CLOCK_UPTIME_RAW, *] | { k: RLIMIT_NOFILE | 5 } then :held
    in [*, (CLOCK_MONOTONIC), *] then :found
    else :none
    end
  end
  def self.matches(x) = (x in RLIMIT_NICE)
  def self.body(x)
    case x
    in 1 then RLIMIT_NOFILE
    else raise "none"
    end
  rescue RuntimeError
    CLOCK_MONOTONIC
  end
end
nofile = Process::RLIMIT_NOFILE
nice = defined?(Process::RLIMIT_NICE) ? Process::RLIMIT_NICE : 74
uptime = defined?(Process::CLOCK_UPTIME_RAW) ? Process::CLOCK_UPTIME_RAW : 72
p Process.guarded(nofile), Process.guarded(nice), Process.guarded([uptime, 1]), Process.guarded({ k: nofile })
p Process.guarded({ k: 5 }), Process.guarded(["a", Process::CLOCK_MONOTONIC]), Process.guarded(73), Process.guarded({ k: 73 })
p Process.matches(nice), Process.matches(nice + 100)
p Process.body(1) == nofile, Process.body(2) == Process::CLOCK_MONOTONIC
# the constants a socket has as an IO, and those of the system's other families
SEEK_DATA = 82
SEEK_HOLE = nil
SOMAXCONN = "own"
IFF_UP = 83
SCM_RIGHTS = 84
Separator = "own"
class IO
  def self.whence = [SEEK_DATA, SEEK_HOLE]
end
class File
  def self.seps = [Separator, SEEK_HOLE]
end
class Socket
  def self.more = [SOMAXCONN, IFF_UP, SCM_RIGHTS, LOCK_EX, SEEK_END]
end
class TCPSocket
  def self.more = [LOCK_EX, SEEK_END]
end
p IO.whence == [IO::SEEK_DATA, IO::SEEK_HOLE], File.seps == ["/", IO::SEEK_HOLE]
p Socket.more == [Socket::SOMAXCONN, Socket::IFF_UP, Socket::SCM_RIGHTS, File::LOCK_EX, 2]
p TCPSocket.more == [File::LOCK_EX, 2]
File.open(__FILE__) do |f|
  f.seek(3, IO::SEEK_DATA)
  p f.pos, f.getc
  f.seek(0, IO::SEEK_HOLE)
  p f.pos == f.size
end
# a class to rescue and one in a pattern
class Mine < StandardError; end
EACCES = Mine
module Errno
  def self.sys
    raise Errno::EACCES, "x"
  rescue ArgumentError, EACCES => e
    e.class
  end
  def self.own
    raise Mine, "x"
  rescue EACCES
    :caught
  end
  def self.kind(x) = (x in EACCES)
end
p Errno.sys, (Errno.own rescue $!.class), Errno.kind(Mine.new)
