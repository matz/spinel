# A bare constant in a reopened builtin: each lexical scope is asked for its own constants, then the ancestors of the
# innermost class, so File's LOCK_EX, which comes from File::Constants, is not seen in a class nested in File.
require "socket"
class File
  def self.early = [LOCK_EX, RDONLY]
end
module Process
  def self.early = helper
  def self.helper = [WNOHANG, CLOCK_MONOTONIC]
end
p File.early == [File::LOCK_EX, File::RDONLY], Process.early == [Process::WNOHANG, Process::CLOCK_MONOTONIC]
LOCK_EX = "top"
RDONLY = nil
WNOHANG = nil
CLOCK_MONOTONIC = "clock"
SEEK_DATA = "data"
SEPARATOR = "sep"
RLIMIT_NOFILE = "files"
p File.early == [File::LOCK_EX, File::RDONLY], Process.early == [Process::WNOHANG, Process::CLOCK_MONOTONIC]

class File
  class << self
    def single = [LOCK_EX, SEEK_DATA, SEPARATOR]
  end
  class Nested
    def all = [LOCK_EX, SEEK_DATA, SEPARATOR]
    def missing = SEEK_HOLE
  end
end
class IO
  class << self
    def single = SEEK_DATA
  end
end
class Socket
  class Nested
    def all = LOCK_EX
  end
end
module Process
  class << self
    def single = RLIMIT_NOFILE
  end
  class Nested
    def all = RLIMIT_NOFILE
  end
end
p File.single, File::Nested.new.all, (File::Nested.new.missing rescue $!.class)
p Socket::Nested.new.all, [IO.single] == [IO::SEEK_DATA]
p Process.single == Process::RLIMIT_NOFILE, Process::Nested.new.all == Process::RLIMIT_NOFILE

# a module around the reopening, with and without a constant of the name
module Around
  CREAT = :around
  RLIMIT_CORE = :around
  class ::File
    def self.around(x)
      case x
      in 1 then CREAT
      else [CREAT, EXCL]
      end
    end
  end
  module ::Process
    def self.around = RLIMIT_CORE
  end
end
EXCL = "excl"
p File.around(1), File.around(2) == [:around, File::EXCL], Process.around == Process::RLIMIT_CORE
