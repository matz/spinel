# A class that saves a method every object has and defines its own over it:
# the saved one is the builtin's, not the def that calls it.
class Money
  attr_reader :v
  def initialize(v) = @v = v
  same = instance_method(:==)
  define_method(:==) { |o| same.bind_call(self, o) || (o.is_a?(Money) && o.v == v) }
  OLD = instance_method(:respond_to?)
  def respond_to?(n, all = false) = n == :magic || OLD.bind_call(self, n, all)
end
a = Money.new(1)
p a == a, a == Money.new(1), a == Money.new(2), a == 1
p a.respond_to?(:magic), a.respond_to?(:zork), a.respond_to?(:v)

# from Kernel and BasicObject by name
class A
  T = Kernel.instance_method(:to_s)
  H = Kernel.instance_method(:hash)
  E = BasicObject.instance_method(:equal?)
  C = Kernel.instance_method(:class)
  N = BasicObject.instance_method(:!)
  def to_s = "A:" + T.bind_call(self)[0, 4]
  def hash = H.bind_call(self) & 0
  def equal?(o) = E.bind_call(self, o) || o == 5
  def class = [C.bind(self).call]
  def ! = !N.bind_call(self)
end
a = A.new
p a.to_s, a.hash, a.equal?(a), a.equal?(5), a.equal?(6), a.class, "#{a}", !a
class B < A
  def to_s = "B" + T.bind(self).call[0, 4]
end
p B.new.to_s
class Shown
  old = Kernel.instance_method(:inspect)
  define_method(:inspect) { "<" + old.bind_call(self)[0, 8] + ">" }
end
p Shown.new

# the saved method is one the class, a module or a class above has
class Twice
  def inspect = "first"
  OLD = instance_method(:inspect)
  def inspect = "<" + OLD.bind_call(self) + ">"
end
p Twice.new
module M
  def to_s = "M"
end
class Mixed
  include M
  OLD = instance_method(:to_s)
  def to_s = "B" + OLD.bind_call(self)
end
puts Mixed.new.to_s
class P
  def hash = 7
end
class Q < P
  OLD = instance_method(:hash)
  def hash = OLD.bind_call(self) + 1
end
p Q.new.hash
class R
  attr_reader :hash
  def initialize = @hash = 3
  old = instance_method(:hash)
  define_method(:hash) { old.bind(self).call + 1 }
end
p R.new.hash

# what the receiver runs before the capture still runs
class Runs
  def one = (puts("one"); Kernel.instance_method(:class)).bind_call(self)
  def two = (puts("two"); Kernel.instance_method(:class)).bind(self).call
  def paren = (Kernel.instance_method(:class)).bind_call(self)
end
p Runs.new.one, Runs.new.two, Runs.new.paren
