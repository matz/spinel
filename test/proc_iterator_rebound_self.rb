# The iterator and its block run in the lambda's invocation.
class IteratorMaker
  def initialize(n)
    @n = n
  end

  def from(value)
    value.instance_exec { -> { 1.times.map { self } } }
  end

  def captured(value)
    value.instance_exec do
      original = self.upcase
      -> { [1].map { [original, self] } }
    end
  end

  def sizes(value)
    value.instance_exec { -> { [1].map { [self, size, empty?] } } }
  end

  def increment
    -> { [1].map { @n += 1 } }
  end

  def plain
    -> { [1].map { GC.start; self } }
  end
end

a = IteratorMaker.new(1)
b = IteratorMaker.new(2)
f = a.from("hello")
p f.call
p b.instance_exec(&f).first.equal?(b)
p f.call

sizes = a.sizes("hello")
p sizes.call
p [1, 2].instance_exec(&sizes)

h = a.captured("abc")
p h.call
p "outer".instance_exec(&h)
p h.binding.receiver

g = a.plain
p g.call.first.equal?(a)
p "world".instance_exec(&g)
p g.call.first.equal?(a)

nested = proc { [1].map { [2].map { self } } }
p 42.instance_exec(&nested)
p nil.instance_exec(&nested)
p false.instance_exec(&nested)

# The inner call evaluates its arguments on the outer receiver, and its
# defaults and block on the inner receiver. Only the iterator is rebound.
saved = "outer".instance_exec do
  "inner".instance_exec(self) do |arg, initial = self|
    -> { [1].map { [arg, initial, self] } }
  end
end
p saved.call
p "third".instance_exec(&saved)

# Bare calls and ivars follow the same receiver as explicit self reads.
first, second = ["abc", "defg"].map do |value|
  value.instance_exec { -> { [1].map { [self, upcase, size] } } }
end
GC.start
p first.call, second.call
p "third".instance_exec(&first)
p first.call, second.call

inc = a.increment
p inc.call
p b.instance_exec(&inc)
p inc.call

# A boxed array receiver can reach the same Proc without a splice.
small, large = [[1, 2], [3, 4, 5]].map do |value|
  value.instance_exec { -> { [1].map { [self, size, empty?] } } }
end
GC.start
p small.call, large.call
p [6].instance_exec(&small)
p small.call

# A lambda that escapes the iterator retains the invocation's receiver.
maker = -> { [1].map { -> { self } }.first }
escaped = b.instance_exec(&maker)
GC.start
p escaped.call.equal?(b), escaped.binding.receiver.equal?(b)
p "again".instance_exec(&escaped)
p escaped.call.equal?(b)

# The captured receiver and its bare-call lookup survive a later rebind.
def size = 99
maker = -> { [1].map { -> { [self, size] } }.first }
saved = "abc".instance_exec(&maker)
GC.start
p saved.call
p "z".instance_exec(&saved)
p saved.call

# A bare call alone must keep the receiver when the maker is stored.
makers = [-> { [1].map { -> { size } }.first }]
saved = "abc".instance_exec(&makers.first)
GC.start
p saved.call
p "z".instance_exec(&saved)
p saved.call

# A class forward gives the iterator a class value. Calls on that self
# still dispatch on the invocation's receiver.
class IteratorClassForward
  def self.run(&block) = instance_eval(&block)
  def self.tag = :forward
end
p IteratorClassForward.run { [1].map { [self, self.tag, tag] } }
