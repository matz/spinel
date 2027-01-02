# spinel: share
# x === y is Kernel's, which asks ==: Comparable's on a class that includes it
# below one with an == of its own, and that of a class below, if it has one.
class Base
  attr_reader :n
  def initialize(n) = @n = n
  def ==(x) = x.is_a?(Base) && @n + 1 == x.n
  def eq(x) = [self == x, self != x, self === x]
  def pick(x)
    case x
    when self then "same"
    else "other"
    end
  end
end

class Child < Base
  include Comparable
  def <=>(x) = x.is_a?(Child) ? @n <=> x.n : nil
  def own(x) = [self == x, self != x, self === x]
end

class Low < Child
  def ==(x) = x.is_a?(Base) && x.n == 9
end

a = Child.new(1)
l = Low.new(1)
p a === Child.new(1), a === Child.new(2), a === l, l === a, l === Child.new(9), l === Base.new(9), a === 5, a === nil
p a.own(Child.new(1)), a.own(Child.new(2)), a.own(l), l.own(Child.new(1)), l.own(Child.new(9)), a.own(3)
p a.eq(Child.new(1)), l.eq(Child.new(9)), Base.new(1).eq(Child.new(2)), Base.new(1).eq(Child.new(1))

boxed = [Child.new(1), Child.new(9), 5, nil]
p boxed.map { |x| a === x }, boxed.map { |x| l === x }, boxed[0] === a, boxed.grep(a).size
either = boxed.size > 3 ? l : a
p either === Child.new(9), either == Child.new(9), either != Child.new(9)

p a.pick(Child.new(1)), a.pick(Child.new(2)), Base.new(1).pick(Child.new(2)), l.pick(Child.new(9))
boxed.each do |x|
  case x
  when a then puts "a"
  when l then puts "l"
  else puts "neither"
  end
  case x
  in ^a then puts "a"
  else puts "not a"
  end
end

# no == above, one below
class Alone
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(x) = @n <=> x.n
  def own(x) = [self == x, self != x, self === x]
end

class Below < Alone
  def ==(x) = x.n == 9
end

p Alone.new(1).own(Alone.new(1)), Alone.new(1).own(Alone.new(2)), Below.new(1).own(Alone.new(1)), Below.new(1).own(Alone.new(9))

# a superclass's == that answers no boolean
class Odd
  def ==(x) = 5
  def eq(x) = [self == x, self != x, self === x]
end

class Even < Odd
  include Comparable
  def <=>(x) = x == 2 ? 0 : nil
end

p Even.new == 2, Even.new != 2, Even.new === 2, Even.new == 3, Even.new != 3, Even.new === 3
p Even.new.eq(2), Even.new.eq(3), Odd.new.eq(3)
