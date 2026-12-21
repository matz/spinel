# The slot determines equality, while each capture keeps its own location.
class Provider
  attr_accessor :x
end
class Child < Provider
end
k = ARGV.empty? ? Provider : Child
obj = k.new
r = k.instance_method(:x)
w = k.instance_method(:x=)
class Provider
  attr_accessor :x
end
r2 = k.instance_method(:x)
w2 = k.instance_method(:x=)
p r == r2, w == w2, r == w
p r.hash == r2.hash, w.hash == w2.hash
p r.source_location == r2.source_location
p w.bind_call(obj, 1), r.bind_call(obj), w2.bind_call(obj, 2), r2.bind_call(obj)
h = {r => :reader, w => :writer}
p h[r2], h[w2]
class Other
  attr_accessor :x
end
k2 = ARGV.empty? ? Other : Child
p r == k2.instance_method(:x)
