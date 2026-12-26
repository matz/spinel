# inject and reduce by an operator an instance variable, a global or a constant holds, a String or a Symbol.
class T
  OPS = "lcm"
  def initialize(o) = @o = o
  def go(a) = a.inject(@o)
  def seeded(a) = a.reduce(100, @o)
  def k(a) = a.inject(OPS)
end
p T.new("gcd").go([12, 18]), T.new(:gcd).go([12, 18]), T.new(:+).go([12, 18]), T.new("+").seeded([1, 2])
p T.new("gcd").k([4, 6]), T.new("gcd").go(4..6)
$op = :max
p([[3, 1], [2]].inject($op)) rescue puts $!.message
begin
  T.new("nope").go([1, 2])
rescue NoMethodError => e
  puts e.message
end
begin
  T.new(3).go([1, 2])
rescue TypeError => e
  puts e.message
end
begin
  T.new(nil).go([1, 2])
rescue TypeError => e
  puts e.message
end
PLUS = :+
p [1, 2].inject(PLUS), ["a", "b"].inject(PLUS), [1.5, 2].inject(1, PLUS)
