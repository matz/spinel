# A lambda a class body calls at once inside an expression of the body
# runs its attribute word in the body's class, and the expression takes
# the word's value, the names of the methods it defines.
class B
  [-> { attr_writer :v }.call]
  X = [-> { attr_accessor :a, :b }.call, 1]
  p X
end
b = B.new
b.v = 1
p b.instance_variable_get(:@v)
b.a = 2
p b.a
