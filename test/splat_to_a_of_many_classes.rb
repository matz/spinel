# `[*x]` where x may be an instance of any of several classes, or a class:
# what each class's to_a answers (its own def, an inherited one, an
# attr_reader's, a Struct's members, a method_missing's), or x itself where
# it has none.

class Listed
  def to_a = [:listed, 1]
end

class Inherits < Listed
end

class Reads
  attr_reader :to_a
  def initialize = @to_a = [:read, 2]
end

Pair = Struct.new(:left, :right)

class Answers
  def method_missing(name, *args)
    name == :to_a ? [:missing, 3] : super
  end
  def respond_to_missing?(name, priv = false) = name == :to_a || super
end

class Plain
  def inspect = "#<Plain>"
end

def spread(x) = [*x]

[Listed.new, Inherits.new, Reads.new, Pair.new(5, 6), Answers.new, Plain.new, Plain].each do |x|
  p spread(x)
end

# (and each class beside a value of a builtin kind: an Array spreads, an Integer stays one value)
[[7, 8], 9, Listed.new].each { |x| p [0, *x] }
