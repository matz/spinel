# spinel: int64
# A class is opened, and one of its methods is defined after a constant. Until
# the def, a call of the method finds Object's: so it does where making the
# constant's value runs code of the program's that makes an instance and calls
# it, and nothing else may run it there.
class Object
  def tag = :object
end

$seen = []

# nothing of the program's runs: other classes have methods of these names
class Other
  def self.new(*) = super()
  def update(*) = self
  def freeze = self
  def size = 1
  def >=(o) = false
  def -@ = self
  def +@ = self
end

module Unused
  def size = 0
  def new = 0
  def freeze = 0
  def update(o) = o
end

class Other
  include Unused
end

class Quiet
end

class Quiet
  PATTERN = /[a-z]+/.freeze
  WIDTH = 0.size >= 8 ? 17 : 8
  TABLE = Hash.new(3).update("a" => 1).freeze
  NONE = Object.new.freeze
  LOWEST = -Float::INFINITY
  TEXT = +"abc"
  NEXT = WIDTH + 1
  def tag = :quiet
end
p Quiet.new.tag, Quiet::WIDTH, Quiet::TABLE, Quiet::TABLE["b"], Quiet::LOWEST, Quiet::TEXT, Quiet::NEXT
p Quiet::NONE.frozen?, Quiet::PATTERN.frozen?, Quiet::TEXT.frozen?
p Other.new.size, Other.new.update(1).class

# a module prepended to a builtin class runs on it
module OnUpdate
  def update(*)
    $seen << Updated.new.tag
    super
  end
end

class Updated
end

class Hash
  prepend OnUpdate
end

class Updated
  TABLE = Hash.new(3).update("a" => 1)
  def tag = :updated
end
p $seen, Updated.new.tag, Updated::TABLE

# ...through a module it includes
module OnShift
  def <<(o)
    $seen << Shifted.new.tag
    super
  end
end

module Between
  include OnShift
end

class Shifted
end

Integer.prepend(Between)

class Shifted
  FLAG = 1 << 4
  def tag = :shifted
end
p $seen, Shifted.new.tag, Shifted::FLAG

# a constant that holds an object with a method of its own
class Adds
  def +(o)
    $seen << Added.new.tag
    o
  end
end

class Added
end

BASE = Adds.new

class Added
  SUM = BASE + 5
  def tag = :added
end
p $seen, Added.new.tag, Added::SUM

# a class of the program's by the name of a builtin one
class Shadow
end

class Shadow
  class Hash
    def initialize(*) = $seen << Shadow.new.tag
  end
  TABLE = Hash.new(3)
  def tag = :shadow
end
p $seen, Shadow.new.tag, Shadow::TABLE.class
