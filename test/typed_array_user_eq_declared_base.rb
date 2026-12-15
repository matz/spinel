# A needle typed by a declared base class holds a subclass whose == the
# base does not define: the lookup asks the classes the value can hold (the
# class facts), not the base alone, so CRuby's `element == object` still
# reaches the subclass's ==. It used to be taken as never equal.
class Base; end
class Coin < Base
  def ==(o) = o == 1
end

# @rbs (Base) -> Integer
def count_in(x) = [1, 2, 1].count(x)

# @rbs (Base) -> bool
def has(x) = [1.0, 2.0].include?(x)

# @rbs (Base) -> untyped
def drop(x)
  a = [1, 2, 1]
  [a.delete(x), a]
end

p count_in(Coin.new), has(Coin.new), drop(Coin.new)
