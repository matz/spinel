# A require of a computed path in a method that nothing calls, in a
# program with a symbol conversion: the method can run only once the
# conversion has, and the conversion's method is defined after the
# program's own requires, so the files those requires load keep their
# places, and the alias in DateTime's singleton class reads their order.
def go(path) = require(path)
require "date"
def f(s) = s.to_sym
p Date.new(2001, 2, 3).to_s
