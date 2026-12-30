# uniq with a block answers a copy of an Array of at most one element without calling the block, as uniq! answers nil;
# a Hash, a Range or an Enumerator of one value calls it
$n = 0
def t(n)
  $n = 0
  r = yield
  puts "#{n}: #{r.inspect} #{$n}"
rescue => e
  puts "#{n}: #{e.class} #{e.message} #{$n}"
end
def key(x) = ($n += 1; x)
t("int") { [1].uniq { |x| key(x) } }
t("float") { [1.5].uniq { |x| key(x) } }
t("string") { ["a"].uniq { |x| key(x) } }
t("symbol") { [:a].uniq { |x| key(x) } }
t("pair") { [[1, 2]].uniq { |a, b| key(a) } }
t("mixed") { [nil].uniq { |x| key(x) } }
t("empty") { [].uniq { |x| key(x) } }
t("two") { [1, 1].uniq { |x| key(x) } }
t("sym proc") { ["a"].uniq(&:size) }
t("no param") { [1].uniq { key(1) } }
t("numbered") { [1].uniq { key(_1) } }
t("break") { [1].uniq { |x| break key(x) } }
t("raise") { [1].uniq { raise "called" } }
t("bang") { [1].uniq! { |x| key(x) } }
t("bang two") { [1, 1].uniq! { |x| key(x) } }
t("bang frozen") { [1].freeze.uniq! { |x| key(x) } }
t("bang break") { ["a"].uniq! { |x| break key(x) } }
t("hash") { { a: 1 }.uniq { |k, v| key(v) } }
h = { b: 2 }
t("hash in a local") { h.uniq { |x| key(x) } }
t("hash to_a") { h.to_a.uniq { |x| key(x) } }
t("range") { (1..1).uniq { |x| key(x) } }
r = 3..3
t("range in a local") { r.uniq { |x| key(x) } }
t("array with a hash inside") { [{ a: 1 }].uniq { |x| key(x) } }
t("nested") { { a: 1 }.uniq { |k, v| [v].uniq { |x| key(x) } } }
t("string range") { ("a".."a").uniq { |x| key(x) } }
t("enumerator") { [1].each.uniq { |x| key(x) } }
t("to_a") { (1..1).to_a.uniq { |x| key(x) } }
t("map") { (1..1).map { |x| x }.uniq { |x| key(x) } }
t("select") { { a: 1 }.map { |k, v| v }.uniq { |x| key(x) } }
t("lazy") { [1].lazy.uniq { |x| key(x) }.to_a }
class Bag < Array
end
t("subclass") { Bag[1].uniq { |x| key(x) } }
S = Struct.new(:a)
class Own
  include Enumerable
  def each = yield(1)
end
t("struct") { S.new(1).uniq { |x| key(x) } }
t("own each") { Own.new.uniq { |x| key(x) } }
[[1], ["a"], [[1, 2]], [], [2, 2], { a: 1 }, 1..1, "a".."a", [1].each, Bag[1], S.new(1), Own.new].each_with_index do |e, i|
  t("untyped #{i}") { e.uniq { |x| key(x) } }
  t("untyped two #{i}") { e.uniq { |x, y| key(x) } }
end
[[1], ["a"], [], [2, 2], Bag[1], [3].freeze].each_with_index { |e, i| t("untyped bang #{i}") { e.uniq! { |x| key(x) } } }
a = [1]
b = a.uniq { |x| x }
b << 2
p a, b
