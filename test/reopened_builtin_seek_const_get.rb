# const_get and const_defined? find IO's own SEEK_HOLE ahead of a top-level one
p IO.const_defined?(:SEEK_DATA), IO.const_defined?(:SEEK_DATA, false), File.const_defined?(:SEEK_DATA)
SEEK_HOLE = :own
p IO.const_get(:SEEK_HOLE) == IO::SEEK_HOLE, IO.const_get(:SEEK_HOLE, false) == IO::SEEK_HOLE
p File.const_get("SEEK_HOLE") == IO::SEEK_HOLE, (File.const_get(:SEEK_HOLE, false) rescue $!.class), File.const_get(:SEEK_DATA) == IO::SEEK_DATA

# a bare read and a pattern both find IO's own constant ahead of an included module's
module Holes
  SEEK_HOLE = 1000
  SEEK_SET = 1000
end
class IO
  include Holes
  def self.holes = [SEEK_HOLE == IO::SEEK_HOLE, SEEK_SET]
  def self.kind(x)
    case x
    in SEEK_HOLE then :hole
    in SEEK_SET then :set
    else :none
    end
  end
end
p IO.holes, IO.kind(IO::SEEK_HOLE), IO.kind(0), IO.kind(1000)

def own(k) = k.const_get(:SEEK_HOLE, false) == IO::SEEK_HOLE
p own(IO)

module Outer
  class File
  end
end
p File.const_get(:SEEK_HOLE) == IO::SEEK_HOLE
SEEK_DATA = :late
