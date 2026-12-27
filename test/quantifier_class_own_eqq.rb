# any?, all?, none?, one? and count given a class ask the class's own
# self.=== when it has one, as a `when Klass` and grep do.

class CP; def self.===(x) = x == 2; end
a = [1, 2]
p a.any?(CP), a.all?(CP), a.none?(CP), a.one?(CP), a.count(CP)
p (1..3).any?(CP), (1..3).one?(CP)
p({1 => 2}.any?(CP))
p [1, 2].each_slice(1).any?(CP)
p ["x", 2].any?(CP), [nil, 2].one?(CP)
p [1, 2].any?(Integer), [1, "s"].all?(Integer), [1].none?(String)
class Sub < CP; end
p a.any?(Sub)
kl = ARGV.empty? ? CP : Integer
p a.all?(kl)
p a.find_index(CP), a.include?(CP)
p a.grep(CP), a.partition { |v| CP === v }
module M; def self.===(x) = x == 1; end
p a.any?(M), a.one?(M)
class CO; def self.===(x) = (puts "eqq #{x}"; false); end
p [1, 2, 3].any?(CO)
KC = ARGV.empty? ? CP : Integer
p a.any?(KC), a.one?(KC)
def quant_in_method(xs) = xs.any?(CP)
p quant_in_method([2]), quant_in_method([1])
class KA; def self.match(x) = x == 2; class << self; alias === match; end; end
p [2].any?(KA), [1].any?(KA)
class QB; def self.===(x) = helper(x); def self.helper(x) = x == 1; end
class QC < QB; def self.helper(x) = x == 2; end
p QC === 2, [2].any?(QC), [1].any?(QB)
class SP; def self.===(x) = super || x == 2; end
p [2].any?(SP), [1].any?(SP), [SP.new].any?(SP)
