# Signatures on the methods of a module that is mixed in: each applies to the
# copy a class runs, as the same signature on the module in a --rbs file does.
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
