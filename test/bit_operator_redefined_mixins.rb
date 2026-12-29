# & | ^ << >> on a value whose class only the run tells, where a builtin's class has the operator by a rest
# parameter, a prepended module or an included one, which stands behind the class's own.
module Mine
  def |(o) = [:mine, o]
  def >>(o) = [:shifted, o]
  def to_a = [:mine]
end

class NilClass
  include Mine
  def ^(*o) = [:nil, o]
end

class TrueClass
  include Mine
end

class FalseClass
  prepend Mine
end

class String
  def <<(*o) = [:push, o]
  def &(*o) = [:and, o]
end

def boxed(x) = [x, :s, 1.5, [3]][0]
def ors(x) = x | boxed(2)
def shifts(x) = x >> boxed(1)
def splat(x, a) = [(x.^(*a) rescue $!.class), (x.<<(*a) rescue $!.class), (x.&(*a) rescue $!.class)]

[nil, true, false, 4].each { |v| p ors(boxed(v)), shifts(boxed(v)) }
p boxed(nil).to_a, boxed(true).to_a
[nil, "s", 4].each { |v| p splat(boxed(v), [1]) }
p splat(boxed(nil), [1, 2])[0], splat(boxed("s"), [1, 2])[1..]
p boxed(nil) ^ 1, boxed("s") << 1, boxed("s") & 1
