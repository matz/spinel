# A super in an exception's own == is Exception#==: the same class, message
# and backtrace, not the same object.
class E < StandardError
  def ==(o) = super
end
class F < E; end
class Tag < StandardError
  attr_reader :tag
  def initialize(m, tag)
    super(m)
    @tag = tag
  end
  def ==(other)
    super && tag == other.tag
  end
end
class Typed < ArgumentError
  def ==(o)
    r = super(o)
    [:typed, r].last
  end
end

a = E.new("m")
p a == E.new("m"), a == E.new("n"), a == a, a == F.new("m"), a != E.new("m")
p a == 1, a == nil, a == "m", a == StandardError.new("m")
list = [E.new("m"), 1, nil, "m", F.new("m")]
p list.map { |x| a == x }, list.include?(E.new("m")), list.index(F.new("m"))
p Tag.new("m", 1) == Tag.new("m", 1), Tag.new("m", 1) == Tag.new("m", 2), Tag.new("m", 1) == Tag.new("x", 1)
p Typed.new("q") == Typed.new("q"), Typed.new("q") == Typed.new("r")
p a.equal?(E.new("m")), a.equal?(a)
