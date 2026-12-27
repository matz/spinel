# A Method of a name an object's class has from Enumerable or Comparable.
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
  def sorter = method(:sort)
  def pairs = method(:each_slice).call(2).to_a
end

f = Bag.new(3, 1, 2, 1)
p f.method(:sort).call
p f.method(:map).call { |x| x * 2 }
p f.method(:select).call { |x| x > 1 }
p f.method(:include?).call(2)
p f.method(:first).call, f.method(:first).call(2)
p f.method(:inject).call(:+), f.method(:reduce).call(10, :+)
p f.method(:tally).call, f.method(:grep).call(1)
p f.method(:group_by).call { |x| x.odd? }
p f.method(:each_with_object).call([]) { |x, a| a << x }
p f.method(:each_with_index).call.to_a
p f.method(:zip).call([7, 8])
p f.sorter.call, f.pairs
m = f.method(:map)
p m.owner, m.arity, m.name, m.receiver.equal?(f)
p [2, 9].map(&f.method(:include?))
p m.unbind.bind(Bag.new(5)).call { |x| x + 1 }

# held away from the call that gives its argument
def member(x) = x.method(:member?)
p member(Bag.new("a", nil)).call(nil), member(Bag.new("a")).call("b")

# a subclass with its own, and through a module
class Own < Bag
  def sort = :own
end
def make(n) = n > 1 ? Bag.new(n, 1) : Own.new(n)
p make(2).method(:sort).call, make(1).method(:sort).call
module Each
  include Enumerable
  def each
    yield 2
    yield 1
  end
end
class Via
  include Each
end
p Via.new.method(:sort).call

# before the include, and after an undef
class Late
  def each = yield(1)
end
begin
  Late.new.method(:sort)
rescue NameError => e
  puts e.message
end
class Late
  include Enumerable
end
class Gone
  include Enumerable
  def initialize(n) = @n = n
  def each = yield(@n)
  undef_method :sort
end
begin
  Gone.new(1).method(:sort)
rescue NameError => e
  puts e.message
end

class Ver
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def below = method(:<)
end
a = Ver.new(1)
b = Ver.new(2)
p a.method(:<).call(b), a.method(:between?).call(b, b)
p a.method(:clamp).call(b, b).v
p a.method(:<).owner, a.method(:<).arity
p a.below.call(b)
h = { gt: a.method(:>) }
p h[:gt].call(b)
p [a, b].map(&a.method(:>=))
