# min_by(n) and max_by(n) without a block: the Enumerator runs the counted
# walk with the block it is given later, and names the call when inspected.
def t(name)
  puts "#{name}: #{yield.inspect}"
rescue NoMethodError, NotImplementedError, TypeError, ArgumentError => e
  puts "#{name}: #{e.class}: #{e.message}"
end
a = [3, 1, 2]
t("1") { a.min_by.each { |x| -x } }
t("2") { a.min_by(2).each { |x| -x } }
t("3") { a.max_by(2).each { |x| -x } }
t("4") { a.min_by(2).with_index { |x, i| -i } }
t("5") { a.max_by(2).with_index { |x, i| i } }
t("6") { a.min_by(2).size }
t("7") { a.min_by(2).to_a }
t("8") { a.min_by(2).next }
t("11") { a.min_by(-1) }
t("12") { a.min_by(-1).each { |x| x } }
t("13") { a.min_by("x").each { |x| x } }
t("14") { { a: 2, b: 1 }.min_by(1).each { |k, v| v } }
t("15") { (1..4).max_by(2).each { |x| x % 3 } }
t("16") { a.each.min_by(2).each { |x| x } }
t("17") { a.min_by(2).with_object(:o).to_a }
t("20") { a.max_by(0).each { |x| x } }
class Bag
  include Enumerable
  def each
    yield 5
    yield 3
    yield 4
  end
end
b = Bag.new
e = b.min_by(2)
p e.size, e.to_a, e.each { |x| x }, b.max_by(1).each { |x| x }
p b.min_by(2).with_index { |x, i| -i }
v = [[3, 1, 2], { a: 1 }, 1..3][ARGV.size]
m = v.min_by(2)
p m, m.each { |x| -x }, m.next, m.size
p v.max_by(2).with_index(5) { |x, i| i }
p v.max_by(2).each_with_index { |x, i| -i }
n = ARGV.empty? ? nil : 2
p [3, 1, 2].min_by(n).each { |x| x }
p %w[bb a ccc].max_by(2).each(&:size)
q = %w[bb a ccc].min_by(1)
p q.each { |s| break s if s == "a"; s.size }
begin
  [3, "a"].min_by(1).each { |x| x }
rescue ArgumentError => e2
  p e2.message
end
p [3, 1, 2].min_by(1.9), [3, 1, 2].min_by(1.9).each { |x| x }
p [3, 1, 2].each.max_by(2)
f = [3, 1, 2].min_by(false)
begin
  f.each { |x| x }
rescue TypeError => e3
  p f, e3.message
end
# (a size of the receiver's own that raises is not taken for a missing one)
class Broken < Bag
  def size = self.missing_count
end
begin
  Broken.new.min_by(2).size
rescue NoMethodError => e4
  p e4.name
end
