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
