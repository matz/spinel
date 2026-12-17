# Method#super_method of a Method captured by a name the run gives, where
# the method behind it is a builtin's.
class K
  def to_s = "K!"
  def inspect = "Kinsp"
  def hi = 1
  def ask(s) = method(s).super_method.owner
end
class L < K
  def hi = 2
  def to_s = "L!"
end
s = :to_s
p K.new.method(s).super_method.owner
p K.new.method(s).super_method.name
p K.new.method(s).super_method.call.start_with?("#<K")
[:to_s, :inspect, :hi].each do |n|
  sm = L.new.method(n).super_method
  p [n, sm.owner, sm.name]
end
p L.new.method(s).super_method.call
p K.new.ask(:inspect)
p K.new.ask(:to_s)
s = :hi
p L.new.method(s).super_method.call
