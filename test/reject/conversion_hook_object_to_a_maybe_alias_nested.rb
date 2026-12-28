# spinel: reject-subclass: an implicit conversion of a value of class Integer through Object#to_a, which the program redefines, is not supported
# A nested `class Object` whose name a conditional alias may bind is read as master reads it: the to_a def counts for Object.
module M
  Object = ::Object if ARGV.empty?
  class Object; def to_a = [:x]; end
end
p [*5]
