# spinel: share
# A <=> that asks == of the same pair again makes the outermost Comparable#==
# false, as CRuby's cmp_equal does, also where the <=> names no == itself: a
# method it calls does, or the one its super reaches, Kernel's among them. None
# of these recurs without end.
class Value
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o.is_a?(Value) && @n == o.n
  def differs?(o) = self != o
  def changed?(o) = differs?(o)
  def eq(o) = [self == o, self != o, self === o]
end

# a method of the superclass, and one that calls it
class Helped < Value
  include Comparable
  def <=>(o) = differs?(o) ? @n <=> o.n : 0
end

class Behind < Value
  include Comparable
  def <=>(o) = changed?(o) ? @n <=> o.n : 0
end

# a method of its own, and the <=> of the class above, which asks
class Ordered < Value
  include Comparable
  def same?(o) = self == o
  def <=>(o) = same?(o) ? 0 : @n <=> o.n
end

class Reversed < Ordered
  def <=>(o) = -super
end

# a method that only the class below lets ask
class Loose < Value
  include Comparable
  def same?(o) = false
  def <=>(o) = same?(o) ? 0 : @n <=> o.n
end

class Strict < Loose
  def same?(o) = self == o
end

# a method and a <=> from modules
module Same
  def same?(o) = self == o
end

module Ordering
  include Comparable
  def <=>(o) = same?(o) ? 0 : @n <=> o.n
end

class Mixed < Value
  include Ordering
  include Same
end

# an == of another class's, which asks back
class Holder
  attr_reader :held
  def initialize(held) = @held = held
  def ==(o) = @held == o.held
end

class Holding < Value
  include Comparable
  def <=>(o) = Holder.new(self) == Holder.new(o) ? 0 : @n <=> o.n
end

# two methods that call one that asks, both, the first and the second of them
class Twice < Value
  include Comparable
  def same?(o) = self == o
  def near?(o) = same?(o)
  def alike?(o) = same?(o)
  def <=>(o) = near?(o) || alike?(o) ? 0 : @n <=> o.n
end

class First < Twice
  def <=>(o) = near?(o) ? 0 : @n <=> o.n
end

class Second < Twice
  def <=>(o) = alike?(o) ? 0 : @n <=> o.n
end

# the default of a parameter
class Defaulted < Value
  include Comparable
  def same?(o, r = (self == o)) = r
  def <=>(o) = same?(o) ? 0 : @n <=> o.n
end

# one that answers nil once it has asked
class Unordered < Value
  include Comparable
  def <=>(o)
    differs?(o)
    nil
  end
end

[Helped, Behind, Ordered, Reversed, Loose, Strict, Mixed, Holding, Twice, First, Second, Defaulted, Unordered].each do |k|
  a = k.new(2)
  b = [k.new(1), k.new(2)]
  p [k, a.eq(b[1]), a.eq(b[0]), a.eq(a), a == b[1], b.include?(a), b.index(a)]
end

# the operands typed, and what asks the <=> itself
p Helped.new(2) == Helped.new(2), Helped.new(2) != Helped.new(1), Strict.new(2) == Strict.new(2)
p [Helped.new(2), Helped.new(1)].min.n, [Behind.new(1), Behind.new(3)].max.n
p [Ordered.new(3), Ordered.new(1), Ordered.new(2)].sort.map(&:n)
p Mixed.new(2) > Mixed.new(1), Mixed.new(5).clamp(Mixed.new(1), Mixed.new(3)).n

# Kernel's <=>, which asks ==, by super
class Topped < Value
  include Comparable
  def <=>(o) = o.is_a?(Topped) ? @n <=> o.n : super
end

p Topped.new(1) != [3, Topped.new(1)][0], Topped.new(1) == [3, Topped.new(1)][1]
p Topped.new(1).eq(3), Topped.new(1).eq(Topped.new(1)), Topped.new(1).eq(Value.new(1))

# the same where a class below has a <=> of its own, which the super does not run
class Above < Value
  include Comparable
  def <=>(o) = o.is_a?(Above) ? @n <=> o.n : super
end

class Under < Above
  def <=>(o) = o == 7 ? 0 : super
end

[Above.new(1), Under.new(1)].each do |a|
  p a.eq(3), a.eq(7), a.eq(Above.new(1)), a.eq(Under.new(2)), a <=> 3, a <=> Above.new(0), a <=> a
end

# a <=> that compares objects of another class, whose own <=> asks: the == that
# is false is the outermost, not the one of the pair that comes again
class Name
  include Comparable
  attr_reader :text
  def initialize(text) = @text = text
  def <=>(o)
    return 0 if self == o
    @text <=> o.text
  end
end

class Item
  attr_reader :name
  def initialize(name) = @name = name
  def ==(o) = equal?(o)
  def eq(o) = [self == o, self != o, self === o]
end

class Named < Item
  include Comparable
  def <=>(o) = @name == o.name ? 0 : @name <=> o.name
end

a = Named.new(Name.new("x"))
b = Named.new(Name.new("x"))
p a.eq(b), a.eq(a), a.eq(Named.new(a.name)), a.eq(Named.new(Name.new("y")))
p a == b, a != b, [a].include?(b), a <=> b, a <=> Named.new(Name.new("y"))

# a class with no superclass, whose <=> answers nil or raises
class Alone
  include Comparable
  def same?(o) = self == o
  def <=>(o)
    same?(o)
    nil
  end
end

class Raising < Alone
  def <=>(o)
    raise ArgumentError, "no order" unless same?(o)
    0
  end
end

p [Alone.new].include?(Alone.new), Alone.new == Alone.new, Alone.new != Alone.new
p [Raising.new].include?(Raising.new), Raising.new == Raising.new, Raising.new != Raising.new
begin
  Raising.new <=> Raising.new
rescue ArgumentError => e
  p e.message
end
