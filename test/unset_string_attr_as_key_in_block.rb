# A Hash literal keyed by an unset String attribute, as the value of the block
# of `map` or `collect`.
class A; attr_accessor :name; end
A.new.name = "s"
o = A.new
set = A.new
set.name = "t"

p [1].map { { o.name => 1 } }
a = [1, 2].collect { |i| { o.name => i } }
a << { "q" => 3 }
p a, a[0].keys, a.first[nil]
p [1].map { { set.name => 1 } }
p (1..2).map { |i| { o.name => i } }
