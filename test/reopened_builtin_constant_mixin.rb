# A module the program mixes into a reopened builtin stands ahead of IO and File::Constants, where File's LOCK_EX and
# SEEK_DATA come from: a bare constant there is the module's.
require "socket"
RDONLY = 1000
module Locks
  LOCK_EX = "locks"
  RDONLY = "read"
end
module Later
  LOCK_EX = "later"
end
module Seeks
  SEEK_DATA = "seek"
  SEPARATOR = "sep"
end
module Outer
  include Seeks
end
module First
  SEEK_CUR = "first"
end
module Last
  SEEK_END = "last"
  LOCK_SH = "last"
end
module Sockets
  LOCK_UN = "sockets"
end
class IO
  prepend First
  include Last
  def self.own = [SEEK_CUR == IO::SEEK_CUR, LOCK_SH]
end
class File
  include Locks
  include Later
  include Outer
  def self.locks = [LOCK_EX, RDONLY]
  def self.seeks = [SEEK_DATA, SEPARATOR]
  def self.above = [SEEK_CUR, SEEK_END == IO::SEEK_END, LOCK_SH]
  class Nested
    def lock = LOCK_EX
  end
end
class BasicSocket
  include Sockets
end
class Socket
  def self.locks = [LOCK_UN, LOCK_NB == File::LOCK_NB]
end
p File.locks, File.seeks, File.above, IO.own, Socket.locks
p((File::Nested.new.lock rescue $!.class))
