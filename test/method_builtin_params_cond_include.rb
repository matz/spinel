# The Method of a builtin's method, where a module that may or may not
# have been given a def of the name is included in the builtin's class: the
# class's own builtin answers ahead of any included module, so the Method
# is the builtin's, with its parameters and its answer.
if ARGV.size < 100
  module Up
    def upcase = "U"
  end
else
  [1]
end
class String
  include Up
end
m = "a".method(:upcase)
p m.parameters, m.arity, m.owner
p m.call
p "b".upcase
if ARGV.size < 100
  module Sz
    def size = 99
  end
end
class Array
  include Sz
end
p [1, 2].method(:size).call, [1, 2].method(:size).owner
