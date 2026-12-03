# A builtin iterator that yields one value to a block of two parameters takes
# it apart as CRuby's yield does: an Array spreads, and an object of the
# program's through its to_ary (nil from it, or none, binds it whole).

class P2; def to_ary = [1, 2]; def inspect = "P2"; end
class P3; def to_ary = [:a, :b]; def inspect = "P3"; end
class NoAry; def inspect = "NoAry"; end
class NilAry; def to_ary = nil; def inspect = "NilAry"; end

o = P2.new
mixed = {k: o, j: [7, 8], n: 3, z: NoAry.new, q: NilAry.new}
mixed.each_value { |m, n| p [m, n] }
mixed.each_key { |m, n| p [m, n] }
{o => 1, [4, 5] => 2}.each_key { |m, n| p [m, n] }
p mixed.transform_values { |m, n| n }
p({o => 1, [4, 5] => 2}.transform_keys { |m, n| n })
p({k: [1, 2]}.transform_values { |a, b| b })
p mixed.values.map { |m, n| n }
p mixed.values.sum(0) { |m, n| n.to_i }
p [o, o].sum { |m, n| n }
p mixed.values.select { |m, n| n }.size
mixed.each_value.each { |m, n| p [:enum, m, n] }

two = [P2.new, P3.new]
two.each { |m, n| p [m, n] }
p two.map { |m, n| n }
p two.each_with_index.map { |(m, n), i| [n, i] }
p two.max_by { |m, n| n.to_s }
p two.flat_map { |m, n| [n] }
two.cycle(1) { |m, n| p n }
p two.zip([0, 1]).map { |(m, n), z| [n, z] }
p [o, nil, 5].map { |m, n| [m, n] }
