# A constant of a module the program mixes into a builtin, read by a path
# through the builtin.
module Mixed
  W = 9
  LIST = [1, 2]
  class Held
    def hi = :hi
  end
end
module Deep
  include Mixed
  D = "deep"
end
module Front
  F = :front
  MAX = -1
end
W = 10
class Range
  include Mixed
end
class Regexp
  include Deep
end
class Float
  prepend Front
end
module Pathy
  SEPARATOR = "mixed"
  Stat = 1
  PI = 3
end
class File
  include Pathy
end
class String
  include Mixed
  W = "own"
end
p Range::W, Range::LIST.sum, Range::Held.new.hi
p Regexp::W, Regexp::D, Regexp::LIST
p Float::F
# (the builtin's own comes first)
p Float::MAX > 1, File::SEPARATOR, File::Stat, File::PI
p String::W, String::LIST
p W, Mixed::W
p defined?(Range::W), defined?(Range::NOPE)
begin
  Hash::W
rescue NameError => e
  puts e.message
end
