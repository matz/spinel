# a block that leaves the method by `return` stops a walk of an endless
# Enumerator, where the method is handed other Enumerators too
def gen = Enumerator.new { |y| k = 0; loop { y << k; k += 1 } }
def mapped(e) = e.map { |x| return x if x > 2; x }
def picked(e) = e.select { |x| return [:at, x] if x > 2; x.odd? }
def sliced(e)
  e.each_slice(2) { |x| return x if x[0] > 2 }
  :none
end
def folded(e) = e.inject { |x, y| return x if y > 3; x + y }
def summed(e) = e.sum { |x| return -x if x > 4; x }
def kept(e) = e.each_with_object([]) { |x, m| return m if x > 2; m << x }
def nested(e) = e.map { |x| [x].each { |y| return y if y > 2 }; x }
def looped(e) = e.map { |x| while x > 2 do return x end; x }
def ensured(e, log)
  e.map { |x| begin; return x if x > 2; ensure; log << x; end; x }
end
def lam(e) = e.first(3).each.map { |x| f = ->(y) { return y * 2 }; f.(x) }
[gen, [1, 2].each, [1, 5].each].each do |e|
  p mapped(e), picked(e), folded(e), kept(e), nested(e), looped(e)
  log = []
  p ensured(e, log), log, lam(e)
end
def letter(e) = e.map { |x| return x if x > "b"; x }
p letter(("a"..).each), letter(%w[a b].each)
p sliced(gen), sliced([1, 2].each), summed(gen), summed([1, 2].each)

# such a block's walk that runs to its end answers what one without a return does
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue => e
  puts "#{n}: #{e.class} #{e.message}"
end
def total(e) = e.sum { |x| return :stop if x == 99; x }
def seeded(e, z) = e.sum(z) { |x| return :stop if x == 99; x }
t(1) { total([1e16, 1.0, -1e16].each) }
t(2) { seeded([1e16, 1.0, -1e16].each, 0) }
t(3) { seeded([0.1, 0.2, 0.3].each, 0.0) }
t(4) { [1e16, 1.0, -1e16].each.sum { |x| break if x == 99; x } }
t(5) { seeded(%w[a b].each, "") }
t(6) { total(%w[a b].each) }
t(7) { total([1, 2r, 3].each) }
def slices(e, n)
  o = []
  e.each_slice(n) { |x| return :stop if x == 99; o << x }
  o
end
def windows(e, n)
  o = []
  e.each_cons(n) { |x| return :stop if x == 99; o << x }
  o
end
[2, 0, -1, 2.9, "2", nil].each do |n|
  t("slices #{n.inspect}") { slices([1, 2, 3].each, n) }
  t("windows #{n.inspect}") { windows([1, 2, 3].each, n) }
end
def pairs(e, o)
  r = []
  e.zip(o) { |x| return :stop if x == 99; r << x }
  r
end
t(8) { pairs([1, 2, 3].each, [4]) }
def range_pairs(e)
  r = []
  e.zip(5..6) { |x| return :stop if x == 99; r << x }
  r
end
t(9) { range_pairs([1, 2, 3].each) }

# zip's other side is known only as the program runs
endless = Enumerator.new { |y| k = 0; loop { y << k; k += 1 } }
others = [[7, 8], 5..6, [1, 2].each, 5, nil]
t(10) { endless.zip(others[ARGV.size]) { |x| break x } }
def zipped(e, o)
  r = []
  e.zip(o) { |x| break if x[0] > 9; r << x }
  r
end
def zip_past(e, o) = e.zip(o) { |x| return x if x[0] > 1 }
others.each_with_index do |o, i|
  t("zipped #{i}") { zipped([1, 2, 3].each, o) }
  t("past #{i}") { zip_past([1, 2, 3].each, o) }
end
def said(x, v)
  puts x
  v
end
t(11) { said("receiver", [1, 2].each).zip(said("argument", others[ARGV.size])) { |x| break x } }

# a seed with its own + adds with it
class Money
  attr_reader :n
  def initialize(n) = @n = n
  def +(o) = Money.new(@n + (o.is_a?(Money) ? o.n : o))
  def inspect = "$#{@n}"
end
t(12) { seeded([1, 2].each, Money.new(5)) }
t(13) { [Money.new(1), Money.new(2)].each.sum(Money.new(5)) { |x| break x if x.n > 9; x } }
