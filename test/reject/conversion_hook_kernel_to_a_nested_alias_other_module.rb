# spinel: reject-subclass: an implicit conversion of a value of class Integer through Kernel#to_a, which the program redefines, is not supported
# A nested `module Kernel` that is an alias of Comparable keeps master's refusal for Kernel's to_a.
module M
  Kernel = ::Comparable
  module Kernel
    def to_a = [:x]
  end
end
def f(v) = [*v]
p f(5)
