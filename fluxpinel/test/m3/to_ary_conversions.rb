# An object with a to_ary is an Array where CRuby converts it: flatten!,
# flat_map, <=>, zip, transpose, to_h, and a block with two parameters.
def t(n); r = begin; yield.inspect; rescue Exception => e; "#{e.class}: #{e.message}"; end; puts "#{n}: #{r}"; end
class Cx; attr_reader :a; def initialize(*a) = @a = a; def to_ary = @a; def inspect = "Cx#{@a}"; end
c = Cx.new(1, Cx.new(2, [3]))
t(1) { [c].flatten }; t(2) { [c].flatten(1) }; t(3) { a = [c]; [a.flatten!, a] }; t(4) { [1].flat_map { c } }; t(5) { [[5]].flat_map { |x| c } }
t(6) { [1] <=> Cx.new(1) }; t(7) { [1] == Cx.new(1) }; t(8) { [0] + c }; t(9) { [c].map { |x, y| [x, y] } }; t(10) { [[1, 2]].flat_map { |x, y| y } }
t(11) { [c].each_with_index.map { |(x, y), i| [x, i] } }; t(12) { [1].concat(c) }; t(13) { a, b = c; [a, b] }; t(14) { [c, c].map(&:a) }; t(15) { [1, 2] & Cx.new(2) }
t(16) { [[c]].flat_map { |x| x } }; t(17) { [c].flat_map(&:itself) }; t(18) { Array(c) }; t(19) { [c].to_h rescue $!.message }; t(20) { [1].zip(c) }
t(21) { [3].product(c) }; t(22) { [c].transpose }; t(23) { [[1, 2], c].to_h { |x, y| [x, y] } }; t(24) { [[0], c].sum([]) }; t(25) { [1].push(*c) }; t(26) { [[c, 1]].assoc(c) }
def ff(*a) = a.flatten!
t(27) { ff(c) }; t(28) { [1, 2] - c }; t(29) { [c].join(",") }; t(30) { [1, 2].values_at(0).replace(c) }
t(31) { {a: c}.flat_map { |k, v| v } }; t(32) { (1..1).flat_map { c } }; t(33) { [[1,2]].each { |a| break a } }
class Nul; def to_ary = nil; def inspect = "nul"; end
class Bad; def to_ary = 1; end
t(40) { [[1].flat_map { Nul.new }, [Nul.new].map { |x, y| [x, y] }, [Nul.new].flatten!] }
t(41) { [1].flat_map { Bad.new } }
t(42) { [Bad.new].each { |x, y| p x } }
l = ->(x, y) { [x, y] }
t(43) { l.call(c) }
t(44) { [[c, 5]].each { |(x, *y), z| p x, y, z } }
