# `IO = Flags` in a module, under a condition or in a loop: `IO::RDONLY` and
# `IO` read Flags where the write has run and the builtin where it has not,
# also with the constant's name defined in another class.
module Flags
  RDONLY = 7
  SEEK_END = "end"
  DIG = 1.5
  PI = 3
  SEPARATOR = "|"
end

module Looped
  n = 0
  while n < 1
    n += 1
    IO = Flags
  end
  p IO::RDONLY
  p IO::SEEK_END
end

module Taken
  if ARGV.empty?
    IO = Flags
    Float = Flags
    Math = Flags
    File = Flags
  end
  p IO::RDONLY, Float::DIG, Math::PI, File::SEPARATOR
  p IO, Math
  def self.flag = IO::RDONLY
end
p Taken.flag

module Skipped
  if ARGV.size > 99
    IO = Flags
    Float = Flags
    Math = Flags
    File = Flags
  end
  p IO::RDONLY, Float::DIG, Math::PI.floor, File::SEPARATOR
  p IO::SEEK_END
  p IO, Math
  def self.flag = IO::RDONLY
  def self.none = IO::MISSING
end
p Skipped.flag
begin
  Skipped.none
rescue NameError => e
  puts e.message
end

module Outer
  IO = Flags
  module Inner
    IO = Skipped if ARGV.size > 99
    p IO::RDONLY
  end
end

class Sock
  DIG = 44
  module Constants
    RDONLY = 44
  end
end
