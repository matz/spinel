# spinel: reject-subclass: an implicit conversion of a value of class Range through Range#to_a, which the program redefines, is not supported
# Another class's own const_set leaves `Object.const_set` the builtin: R is Range again, and `class R` reopens Range.
class Own; end
class Foo
  def self.const_set(n, v) = nil
end
R = Own
Object.const_set(:R, Range)
class R; def to_a = [:own]; end
p [*(1..3)]
