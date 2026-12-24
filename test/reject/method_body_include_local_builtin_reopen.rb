# An include in a method body of a module that a local holds, in the
# reopening of a builtin, is refused when a module of the program brings a
# method: the builtin does not get the method. It compiled before, and
# `[1].twice` raised NoMethodError where CRuby prints [1, 1].
module Twice
  def twice = self + self
end
class Array
  def self.mix(mod) = include(mod)
end
Array.mix(Twice)
p [1].twice
