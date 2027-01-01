# spinel: share
# A bare `send(:op, *args)` whose operator the program defines, or answers by
# method_missing, binds the splat by that method's parameters: a rest takes
# every element, and a wrong count is that method's ArgumentError.
class Rest
  attr_reader :v
  def initialize(v) = @v = v
  def +(*o) = [:plus, *o]
  def -(*o) = o.size
  def <(a, *o) = [a, o]
  def <=>(*o) = v <=> o[0].v
  def *(*o, **k) = [o, k]
  define_method(:/) { |*o| [:div, *o] }
  def add(*o) = [:add, *o]
  alias_method :%, :add

  def plus(*a) = send(:+, *a)
  def minus(*a) = public_send(:-, *a)
  def lt(*a) = __send__(:<, *a)
  def cmp(*a) = send(:<=>, *a)
  def mul(*a, **k) = send(:*, *a, **k)
  def div(*) = send(:/, *)
  def mod(*a) = send(:%, *a)
end

r = Rest.new(1)
p r.plus, r.plus(1), r.plus(1, 2)
p r.minus, r.minus(1), r.minus(1, 2, 3)
p r.lt(1), r.lt(1, 2, 3)
p r.cmp(Rest.new(2)), r.cmp(Rest.new(0))
p r.mul(1), r.mul(1, x: 2), r.mul(x: 3)
p r.div(1), r.div(1, 2)
p r.mod(1), r.mod(1, 2)

class Sub < Rest
  def +(*o) = [:sub, *o]
end
p Sub.new(1).plus(1), Sub.new(1).plus(1, 2)

class Fixed
  def [](i) = [:aref, i]
  def []=(i, v)
    @set = [i, v]
  end
  def get(*a) = send(:[], *a)
  def set(*a) = send(:[]=, *a)
end
f = Fixed.new
p f.get(1), f.set(1, 2)
[[], [1, 2]].each do |a|
  f.get(*a)
rescue ArgumentError => e
  puts e.message
end
begin
  f.set(1)
rescue ArgumentError => e
  puts e.message
end

class Missing
  include Comparable
  attr_reader :v
  def initialize(v) = @v = v
  def <=>(o) = v <=> o.v
  def method_missing(name, *a) = [name, *a]
  def respond_to_missing?(name, priv = false) = true
  def plus(*a) = send(:+, *a)
  def aref(*a) = send(:[], *a)
  def lt(*a) = send(:<, *a)
  def eq(*a) = send(:==, *a)
end
m = Missing.new(1)
p m.plus, m.plus(1), m.plus(1, 2), m.aref(1, 2, 3)
p m.lt(Missing.new(2)), m.lt(Missing.new(0)), m.eq(Missing.new(1)), m.eq(Missing.new(2))

# self is the singleton class here, not the class
class Single
  class << self
    p send(:==, Single), send(:==, self), send(:!=, Single)
    one = [self]
    p send(:==, *one)
    [1].each { p send(:==, Single) }
    "s".instance_eval { p send(:==, "s") }
  end
end
