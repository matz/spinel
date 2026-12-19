# `x.method(:sym)` on a receiver that is a call answering a value of more
# than one class calls the program's own `method` of each class that has
# one, the builtin's for the rest, and evaluates the receiver once.
class Probe
  def method(n) = [:probe, super]
  def size = 0
end

class Gauge
  def method(n) = [:gauge, n]
  def size = 9
end

class Plain
  def size = 3
end

objs = [Probe.new, Gauge.new, Plain.new]
r = objs[0].method(:size)
p r[0], r[1].call
p objs[1].method(:size)
p objs[2].method(:size).call
p Probe.new.method(:size)[0]

$count = 0
def pick(objs, i)
  $count += 1
  objs[i]
end
p pick(objs, 1).method(:x)
p pick(objs, 2).method(:size).arity
p $count
