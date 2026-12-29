# A class-side attr_accessor writer sent with a splat evaluates the splat once and answers the value it wrote.
class Base; class << self; attr_accessor :label; end; end
class V1 < Base; end
class V2 < V1; end
class Plain; end
$n = 0
def v = ($n += 1; ["x"])
def sp(k) = k.send(:label=, *v)
p sp(V2), $n, V2.label
begin; sp(Plain); rescue NoMethodError => e; puts e.message; end
p $n
def mp(k) = k.send(:label=, *v.map { |x| $n += 1; x * 2 })
p mp(V1), $n
