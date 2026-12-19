# <, <=, > and >= on an instance of a subclass of String compare as String#<=> does; sort, min and
# max on String, Array and Hash subclasses.
def t; yield; rescue Exception => e; "#{e.class}: #{e.message}"; end
class SS < String; end
class AA < Array; end
class HH < Hash; end
a = SS.new("a"); b = SS.new("b")
p t { a < b }, t { a <= b }, t { a > b }, t { a >= b }, t { a <=> b }, t { a == b }, t { a == SS.new("a") }
p t { a.between?(a, b) }, t { b.clamp(a, a).to_s }, t { a < "b" }, t { "a" < b }, t { a < 1 }
p t { [b, a].sort.map(&:to_s) }, t { [b, a].min.to_s }, t { [b, a].max.to_s }, t { [b, a].minmax.map(&:to_s) }
p t { [b, a].sort { |x, y| y <=> x }.map(&:to_s) }, t { [b, a].sort_by(&:to_s).map(&:to_s) }
p t { a.eql?(SS.new("a")) }, t { a.equal?(a) }, t { a.casecmp(b) }, t { a.casecmp?(b) }
x = AA.new([1, 2]); y = AA.new([1, 3])
p t { x <=> y }, t { x == y }, t { x == AA.new([1, 2]) }, t { x < y }, t { [y, x].sort.map(&:to_a) }, t { [y, x].min.to_a }, t { [y, x].max.to_a }
p t { [[3], AA.new([1])].sort.map(&:to_a) }, t { x.eql?(AA.new([1, 2])) }, t { x.hash == AA.new([1, 2]).hash }
h = HH.new; h[1] = 2; g = HH.new; g[1] = 3
p t { h == g }, t { h == {1 => 2} }, t { h < {1 => 2, 3 => 4} }, t { h <= h }, t { h > g }, t { h >= {} }, t { h <=> g }
p t { [h, g].sort }, t { [h, g].min }, t { h.eql?(HH.new.merge(1 => 2)) }
p t { [SS.new("b"), "a"].sort }, t { [SS.new("b"), "a"].min }, t { ["b", SS.new("a")].max }
p t { SS.new("a") <=> "b" }, t { "a" <=> SS.new("b") }
p t { SS.new("abc") =~ /b/ }, t { SS.new("a") + SS.new("b") }, t { SS.new("a") * 2 }
p t { Comparable.instance_method(:<).bind(SS.new("a")).call(SS.new("b")) }
p t { SS.new("a").clamp("a", "c").to_s }
p t { SS.new("a").between?("a", "c") }
