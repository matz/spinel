# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# `class ::Foo` in `class << self` opens the top-level Foo: its `R = Range` writes Foo::R.
class Foo; end
class << self
  class ::Foo
    R = Range
  end
end
class Foo::R
  def to_a = [:own]
end
p [*(1..3)]
