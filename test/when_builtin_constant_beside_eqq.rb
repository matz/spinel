# A `when` whose pattern is a builtin's constant compares with that object,
# also in a program with a class of its own whose === (or an alias of ==)
# takes other values: no object of that class is the pattern there, in
# `when Encoding::UTF_8` or a splat of a constant Array of encodings.
class Rule
  attr_reader :type
  def initialize(type) = @type = type
  def ==(other) = type == other.type
  alias === ==
end
WIDE = [Encoding::UTF_16BE, Encoding::UTF_16LE].freeze
def kind(s)
  case s.encoding
  when Encoding::UTF_8 then :utf8
  when *WIDE then :wide
  when Encoding::BINARY then :binary
  else :other
  end
end
p kind("a"), kind("a".b)
p Rule.new(1) == Rule.new(1), Rule.new(1) === Rule.new(2)
p "e\u0301".unicode_normalize(:nfc).length

# a pattern that may be one of them still asks it
class Above
  def initialize(n) = @n = n
  def ===(x) = x.is_a?(Integer) && x > @n
end
def above(x)
  case x
  when *[Above.new(10), "a", nil] then :hit
  else :miss
  end
end
p above(11), above(3), above("a"), above(nil)
