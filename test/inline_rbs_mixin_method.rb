# Inline RBS on the methods of a module mixed in with include, extend and
# prepend: the signature applies to the copy each class runs, and the program
# prints what CRuby prints.
module Acc
  #: () -> Integer
  def size2
    @items.size * 2
  end
end

class Box
  include Acc
  def initialize
    @items = [1, 2]
  end
end

class Crate
  include Acc
  def initialize
    @items = %w[a b c]
  end
end

p Box.new.size2, Crate.new.size2

module Named
  #: () -> String
  def label
    "#{@name}!"
  end

  #: (String) -> String
  def greet(s) = "#{s} #{@name}"

  #: () { (String) -> String } -> String
  def wrap
    yield(@name)
  end

  # @rbs xs: Array[String]
  # @rbs return: Integer
  def count_in(xs)
    xs.count(@name)
  end

  def plain(v) = v
end

module Deep
  include Named

  #: () -> String
  def twice_label = label + label
end

class First
  include Deep
  def initialize(n) = @name = n
end

class Second
  include Named
  def initialize(n) = @name = n
end

class Klass
  extend Named
  @name = "cls"
end

module Loud
  #: (String) -> String
  def say(s) = super(s).upcase
end

class Speaker
  prepend Loud
  def say(s) = s + "?"
end

v = [1, "ab"][1]
a = First.new("x")
b = Second.new("y")
p a.label, a.greet(v), a.wrap { |s| s + v }, a.count_in(["x", v, "x"]), a.twice_label
p b.label, b.greet(v), b.wrap { |s| s * 2 }, b.count_in([v]), b.plain(v), b.plain(1)
p Klass.label, Klass.greet(v)
p Speaker.new.say(v)

module Shape
  #: () -> String
  def label = "shape"

  #: () -> Integer
  def sides = 0

  #: (Integer) -> Array[Integer]
  def reps(n) = Array.new(n, sides)
end

class Sq
  include Shape
  def sides = 4
end

class Sub < Sq
  def label = "sub:" + super
end

p Sq.new.label, Sq.new.sides, Sq.new.reps(2), Sub.new.label, Sub.new.reps(1)
