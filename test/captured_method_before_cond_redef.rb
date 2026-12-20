# A Method or UnboundMethod captured before a reopening defines the method
# again under a run-time condition keeps the definition it was taken from.
class A
  def m = :a1
end
um = A.instance_method(:m)
mm = A.new.method(:m)
class A
  def m = :a2 if ARGV.size < 100
end
p um.bind_call(A.new)
p mm.call
p um.bind_call([A.new, 1].first)
p A.new.m
um2 = A.instance_method(:m)
p um2.bind(A.new).call
p um.bind_call((puts "x"; A.new))
p um.bind_call((puts "y"; [A.new, 1]).first)
