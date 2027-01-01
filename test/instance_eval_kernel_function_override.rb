# A Kernel function's call in an instance_eval or instance_exec block runs
# the method of the name that the receiver's own class has.
class C
  def bare = instance_eval { puts("x") }
  def onself = instance_eval { self.puts("x") }
  def exec = instance_exec(1) { |i| puts("z#{i}") }
  def conv = instance_eval { Integer("5") }
  def selfconv = instance_eval { self.Integer("5") }
  def fmt(*a) = instance_eval { format("%s-%s", *a) }
  def value = instance_eval { [format("%d", 3), 1] }
  def nested = instance_eval { [1, 2].each { |i| puts(i) } }
end

class D < C
  def puts(x) = p([:own, x])
  def Integer(x) = "own int #{x}"
  def format(f, *a) = [f, a]
end

class E < D
  def puts(x) = super("e#{x}")
end

[C.new, D.new, E.new].each do |o|
  o.bare
  o.onself
  o.exec
  p o.conv, o.selfconv, o.fmt(1, 2), o.value
  o.nested
end

# at the top level, on a value of either class
def pick(i) = i == 0 ? C.new : D.new
2.times { |i| pick(i).instance_eval { puts("top") } }
C.new.instance_eval { puts("c") }
D.new.instance_eval { puts("d") }

# on another object than the method's own self
class Other
  def initialize(o) = @o = o
  def puts(x) = p([:other, x])
  def go = @o.instance_eval { puts("o") }
end
Other.new(C.new).go
Other.new(D.new).go

class K
  def self.make = new.instance_eval { puts("made"); self }
end

class L < K
  def puts(x) = p([:l, x])
end
p K.make.class, L.make.class
