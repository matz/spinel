# Object's `!` and implied to_str answer until a class's own defs have run,
# for an exception class too, whose self is the exception itself.
class Object
  def to_str = "O #{self.class}"
  def ! = [:not, self.class]
end

class Err < StandardError
  TEXT = "a: " + new("m")
  NOT = !new("m")
  def to_str = "own"
  def ! = :own
end

class Low < Err
  TEXT = "b: " + new("m")
end

p Err::TEXT, Err::NOT, Low::TEXT
p "a: " + Err.new("m"), !Err.new("m"), !Low.new("m")

class Box
  NOT = [!new, (not new)]
  def ! = :own
end
p Box::NOT, !Box.new, (not Box.new)
