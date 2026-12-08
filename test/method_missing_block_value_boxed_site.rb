# A method_missing that hands its block on as a value calls it in one body
# for every call it takes: a call on a boxed receiver (`x.select { }` over
# objects read out of an Array) hands it a block answering true or false,
# beside a call whose block answers an Integer or nil. The block's answer
# is known only at run time, where select read it as the Integer's and kept
# every element.
class D
  def initialize(o) = @o = o
  def method_missing(m, *a, &b) = @o.__send__(m, *a, &b)
  def respond_to_missing?(m, priv = false) = @o.respond_to?(m, priv)
end
a = D.new([3, 1, 2])
r = D.new(1..4)
h = D.new({ a: 1, b: 2 })
[a, r].each do |x|
  p x.select { |v| v > 1 }
  p x.reject { |v| v > 1 }
  p x.map { |v| v * 2 }
  p x.count { |v| v.odd? }
end
p h.min { |p, q| q[1] <=> p[1] }
p h.max { |p, q| p[1] <=> q[1] }
p h.select { |k, v| v > 1 }
