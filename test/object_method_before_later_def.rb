# A program class's later def of a name every object has (hash, eql?,
# <=>, instance_variables, respond_to?) is not in force for a call that
# runs before the def. That call gets Object's method.
class C
  attr_reader :n
  def initialize(n) = @n = n
end

a = C.new(1)
b = C.new(1)

def facts(x, y)
  [x.hash.is_a?(Integer), x.eql?(y), (x <=> y), x.instance_variables, x.respond_to?(:zz)]
end

p facts(a, b)
p facts(a, a)
p [a, b].uniq.size
p((([a, b].sort rescue $!.class)))

class C
  def hash = n.hash
  def eql?(o) = o.is_a?(C) && n == o.n
  def <=>(o) = n <=> o.n
  def instance_variables = [:@hidden]
  def respond_to?(m, priv = false) = m == :zz || super
end

p facts(a, b)
p [a, b].uniq.size
p [C.new(2), a].sort.map(&:n)
p [a].include?(b)
p({a => :x}[b])
