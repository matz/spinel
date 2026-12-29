# An Enumerator::Chain holds its sources: inspect shows them, a walk reads
# them as they are then, and each with a block answers the chain.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue StandardError, NotImplementedError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
t("new") { Enumerator::Chain.new([1], [3]) }
t("new none") { Enumerator::Chain.new }
t("new range") { Enumerator::Chain.new([1], 2..3) }
t("new hash") { Enumerator::Chain.new({ a: 1 }, ["x"]) }
t("plus") { [1].each + [2, 3] }
t("plus twice") { [1].each + [2] + [3] }
t("chain") { [1].chain([2]) }
t("chain none") { [1].chain }
t("range chain") { (1..2).chain([3]) }
t("each chain") { [1].each.chain([2]) }
t("to_s") { Enumerator::Chain.new([1]).to_s.sub(/0x\h+/, "XX") }
t("interp") { "#{[1].chain([2])}".sub(/0x\h+/, "XX") }
t("lazy") { [1].chain([2]).lazy }
t("class") { [[1].chain([2]).class, ([1].each + [2]).class, Enumerator::Chain.new([1]).class] }
t("in array") { [[1].chain([2]), 1] }
t("size") { [[1].chain([2, 3]).size, Enumerator::Chain.new([1], 2..5).size] }
t("dup") { [1].chain([2]).dup }
t("equal") { [1].chain([2]) == [1].chain([2]) }
t("nested") { [1].chain([2].chain([3])) }
t("changed") { a = [1]; c = a.chain([2]); a << 5; c }
t("generator") { Enumerator.new { |y| y << 1 }.chain([2]).inspect.sub(/0x\h+/, "XX") }
class Bag
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
  def inspect = "bag"
end
def bx(x) = [x, "z"][0]
t("bag") { [Bag.new(7, 8).chain([1]), Bag.new(7).chain.to_a, [1].chain(Bag.new(3)).to_a] }
t("boxed") { [bx([1]).chain([2]), bx({ a: 1 }).chain([2]).to_a] }
t("boxed bad") { bx(5).chain([2]) }
t("items") { [[1].chain([2]).map { |x| x + 1 }, [1].chain([2]).sum, [1].chain(%w[a]).to_a, [3].chain([1]).sort, [1].chain([2]).include?(2)] }
t("next") { e = [1].chain([2]); [e.next, e.next, (e.next rescue "stop")] }
t("rewind") { e = [1].chain([2]); e.next; e.rewind; e.next }
t("each block") { r = []; x = [1].chain([2]).each { |v| r << v }; [r, x.class] }
t("each_with_index") { [5].chain([6]).each_with_index.to_a }
t("hash pairs") { r = []; { a: 1 }.chain([[:b, 2]]).each { |k, v| r << [k, v] }; r }
t("endless") { (1..).chain([1]).first(3) }
t("lazy operand") { [1].chain([2].lazy).to_a }
t("break") { [1, 2].chain([3]).each { |x| break x * 10 if x == 2 } }
t("sort_by") { [3, 1].chain([2]).sort_by { |x| -x } }
t("zip") { [3, 1].chain([2]).zip([4, 5]) }
t("each_slice block") { r = []; [1, 2].chain([3]).each_slice(2) { |s| r << s }; r }
t("inject") { [1, 2].chain([3]).inject { |a, b| a * 10 + b } }
t("each self") { c = [1].chain([2]); d = [1].each + [2]; [c.each { }.equal?(c), d.each { }.equal?(d), c.each { }] }
t("live") { a = [1]; r = []; a.chain([9]).each { |x| r << x; a << 5 if r.size == 1 }; r }
t("live hash") { h = { a: 1 }; c = h.chain([2]); h[:b] = 3; c.to_a }
t("twice") { c = [1].chain(2..3); [c.to_a, c.to_a, c.first, c.first(2), c.count, c.min] }
t("nested walk") { c = [1, 2].chain([3]); r = []; c.each { |x| c.each { |y| r << x * y } }; r }
