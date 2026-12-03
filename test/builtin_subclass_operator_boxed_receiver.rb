# An operator a subclass of String, Array or Hash defines runs on a boxed
# instance (one read out of an Array that also holds a plain String), as it
# does on a typed one; its super still reaches the builtin's operator.

class SafeBuffer < String
  def <<(v) = super(v.gsub("<", "&lt;"))
  def *(n) = "times #{n}"
  def +(o) = "plus #{o}"
  def %(o) = "mod #{o}"
  def -(o) = "minus #{o}"
end

class Bag < Array
  def -(o) = :bag_minus
  def +(o) = [:bag_plus, super(o)]
  def *(o) = :bag_times
  def %(o) = :bag_mod
  def <<(o) = :bag_push
  def &(o) = :bag_and
  def |(o) = :bag_or
end

class Dict < Hash
  def <<(o) = :dict_push
  def -(o) = :dict_minus
end

class AliasBuffer < String
  def concat(v) = super(v.upcase)
  alias << concat
end

module Shout
  def <<(o) = super(o.upcase)
end
class ShoutBuffer < String
  prepend Shout
end

b = [SafeBuffer.new("<b>"), "plain"].first
b << "<i>"
p b
p b * 2
p b + "x"
p b % 1
p b - 1

g = [Bag.new([1]), "s"].first
p g - [1]
p g + [2]
p g * 2
p g % 2
p g << 3
p g & [1]
p g | [1]
p g

h = [Dict.new, "s"].first
p h << 1
p h - 1

c = [AliasBuffer.new("a"), "x"].first
c << "b"
p c

s = [ShoutBuffer.new("a"), 1].first
s << "b"
p s

# plain values in the same slots keep the builtin operators
x = [String.new("str"), Bag.new([0])].first
x << "!"
p x
p x + "?"
p x * 2
y = [[1, 2], SafeBuffer.new("q")].first
p y - [1]
p y + [3]
p y << 4
