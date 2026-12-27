def t(n)
  r = yield
  puts "#{n}: #{r.inspect}"
rescue => e
  puts "#{n}: #{e.class}: #{e.message}"
end
t("int size") { (1..).reverse_each.size }
t("int block") { (1..).reverse_each { |x| p x } }
t("int excl") { (1...).reverse_each { |x| p x } }
t("int enum") { (1..).reverse_each.class }
t("int slice size") { (1..).reverse_each.each_slice(2).size }
t("int cons size") { (1..).reverse_each.each_cons(2).size }
t("int wi size") { (1..).reverse_each.with_index.size }
t("int ewi size") { (1..).reverse_each.each_with_index.size }
t("int slice first") { (1..).reverse_each.each_slice(2).first }
t("int first") { (1..).reverse_each.first(2) }
t("int map") { (1..).reverse_each.map { |x| x } }
t("int to_a") { (1..).reverse_each.to_a }
t("int lazy") { (1..).reverse_each.lazy.first(1) }
t("str block") { ("a"..).reverse_each { |x| p x } }
t("str excl") { ("a"...).reverse_each { |x| p x } }
t("str size") { ("a"..).reverse_each.size }
t("str enum") { ("a"..).reverse_each.class }
t("str first") { ("a"..).reverse_each.first(2) }
t("str next") { ("a"..).reverse_each.next }
t("str to_a") { ("a"..).reverse_each.to_a }
t("str slice size") { ("a"..).reverse_each.each_slice(2).size }
t("str bounded") { ("a".."c").reverse_each { |x| p x } }
t("str bounded size") { ("a".."c").reverse_each.size }
t("str beginless") { (.."c").reverse_each { |x| p x } }
t("float") { (1.0..).reverse_each { |x| p x } }
t("float bounded size") { (1.0..2.0).reverse_each.size }
t("int float end") { (1..3.5).reverse_each.to_a }
t("beginless slice size") { (..5).reverse_each.each_slice(2).size }
t("beginless slice") { (..5).reverse_each.each_slice(2).first(2) }
s = "a"
r = (s..)
t("var str") { r.reverse_each { |x| p x } }
[(1..), ("a"..), (1..3), ("a".."c")].each do |g|
  t("poly #{g.inspect}") { g.reverse_each { |x| p x } }
  t("poly size #{g.inspect}") { g.reverse_each.size }
  t("poly slice size #{g.inspect}") { g.reverse_each.each_slice(2).size }
  t("poly first #{g.inspect}") { g.reverse_each.first }
end
t("to_a") { ("a"..).to_a }
f = (1.5..)
t("var float") { f.reverse_each { |x| p x } }
t("float each") { f.each { |x| p x } }
t("float beginless") { (..1.5).reverse_each { |x| p x } }
[f, (..1.5), (1.5..2.5)].each { |g| t("poly #{g.inspect}") { g.reverse_each { |x| p x } } }
e = ("a"...)
def rev(r) = r.reverse_each { |x| return x }
t("param str") { rev(e) }
t("param ok") { rev("a".."c") }
en = (1..).reverse_each
t("slice") { en.each_slice(2).size }
t("cons") { en.each_cons(2).size }
t("with_index") { en.with_index.size }
t("with_index 1") { en.with_index(1).size }
t("each_with_index") { en.each_with_index.size }
t("with_object") { en.with_object([]).size }
t("map") { en.map.size }
t("select") { en.select.size }
t("cycle") { en.cycle.size }
t("cycle 2") { en.cycle(2).size }
t("each_entry") { en.each_entry.size }
t("group_by") { en.group_by.size }
t("count") { en.count }
t("take") { en.take(1) }
s = ("a"..).reverse_each
t("s slice") { s.each_slice(2).size }
t("s with_index") { s.with_index.size }
t("s map") { s.map.size }
t("s cycle") { s.cycle.size }
t("each_entry float") { f.each_entry { |x| p x } }
class Step
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def succ = Step.new(@n + 1)
  def <=>(o) = @n <=> o.n
  def inspect = "s#{@n}"
end
t("obj") { (Step.new(1)..).reverse_each { |x| p x } }
t("obj ok") { (Step.new(1)..Step.new(3)).reverse_each { |x| p x } }
[(Step.new(1)..), (Step.new(1)...Step.new(3))].each { |g| t("poly obj") { g.reverse_each { |x| p x } } }
sr = (Step.new(1)..Step.new(3))
t("rev") { sr.reverse_each { |x| p x } }
t("ewi") { sr.each_with_index { |x, i| p [x, i] } }
t("ee") { sr.each_entry { |x| p x } }
t("slice") { sr.each_slice(2) { |x| p x } }
t("cons") { sr.each_cons(2) { |x| p x } }
t("ewo") { sr.each_with_object([]) { |x, a| a << x } }
t("map") { sr.map { |x| x.n } }
t("each") { sr.each { |x| x.n } }
t("rev sym") { sr.reverse_each(&:n) }
t("rev brk") { sr.reverse_each { |x| break x } }
x = sr.each_with_index { |a, i| a }
p x, x.equal?(sr)
t("endless") { (Step.new(1)..).reverse_each { |x| p x } }
t("endless ewi") { (Step.new(1)..).each_with_index { |x, i| break x if i > 1 } }
t("rev size") { sr.reverse_each.size }
t("rev enum") { sr.reverse_each.next }
