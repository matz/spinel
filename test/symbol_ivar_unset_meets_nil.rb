# A Symbol ivar initialize sets on one path alone is nil after the other: a comparison with nil, and its class, say so.
class Mark
  def initialize(on)
    @s = :set if on
    @other = :set if on
  end
  def eq = [@s == nil, @s != nil, nil == @s, nil != @s]
  def same = [@s === nil, @s.equal?(nil), @s.eql?(nil), nil === @s]
  def kind = @s.class
  def by_local = (x = @s; x == nil)
  def both = [@s == @other, @s.eql?(@other), @s == :set, @s != :set]
end
[Mark.new(false), Mark.new(true)].each do |m|
  p m.eq, m.same, m.kind, m.by_local, m.both
end

# ...beside a variable of another type that is unset too
class Pair
  def initialize(on)
    @s = :set if on
    @t = "text" if on
  end
  def alike = [@s.eql?(@t), @s.equal?(@t), @t.eql?(@s)]
end
p Pair.new(false).alike, Pair.new(true).alike

# ...and beside a value of any type
class Any
  def initialize(on)
    @s = :set if on
    @none = nil
  end
  def none = [@s.eql?(@none), @s.equal?(@none), @none.eql?(@s), @none.equal?(@s)]
  def with(o) = [@s.eql?(o), @s.equal?(o), o.eql?(@s)]
end
[Any.new(false), Any.new(true)].each do |a|
  p a.none, [nil, :set, "set", 1].map { |o| a.with(o) }
end
