class A
  def m(x) = x
end
class B < A
  def m(x) = [:b, x]
end
p A.new.m(1)
k = ARGV.empty? ? A : B
unbound = k.instance_method(:m)
bm = [unbound.bind(k.new)].first
p bm.call("text")
