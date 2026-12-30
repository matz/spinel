# A method defined on one object that takes other parameters than its class's: the class's runs until the def has,
# and for a dup, with the arguments the call passed.
class Bag
  def call(a, b = 2) = [:c, a, b]
end
x = Bag.new
y = Bag.new
def ask(o, *a) = o.call(*a)
def one(o) = o.call(5)
p ask(x, 1), ask(x, 1, 3), one(x), x.send(:call, 1), x.public_send(:call, 9, 8)
m = x.method(:call)
p m.call(1)
class << x
  def call(a, b = 20, c = b + 1)
    [:s, a, b, c]
  end
end
def y.call(a, b = 200) = [:y, a, b]
p ask(x, 1), ask(x, 1, 3), one(x), x.send(:call, 1), x.public_send(:call, 9, 8)
p one(y), ask(y, 1, 3), one(Bag.new), y.method(:call).arity, x.method(:call).arity
p x.method(:call).parameters
p [x, y, Bag.new].map { |o| o.call(0) }
