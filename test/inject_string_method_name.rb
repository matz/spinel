# inject and reduce take the method's name as a String literal too, an operator's or another method's.
class V
  attr_reader :x
  def initialize(x) = @x = x
  def add(o) = V.new(@x + o.x)
  def +(o) = V.new(@x + 10 * o.x)
end
p [1, 2, 3].inject("+"), (1..4).reduce(2, "*")
p [12, 18].inject("gcd"), [12, 18].inject(100, "gcd"), (4..6).inject("lcm")
p [[1], [2]].inject("concat"), [[1, 2], [2]].inject("union")
p [{ a: 1 }, { b: 2 }].inject("merge"), [{ a: 1 }, { b: 2 }].reduce({}, "merge")
p [3, 5].inject("<=>"), [3, 5].inject("=="), [3, 5].inject("!=")
p [V.new(1), V.new(2)].inject("add").x, [V.new(1), V.new(2)].inject("+").x
p [].inject("gcd"), [7].inject("gcd")
begin
  [1, 2].inject("nope")
rescue NoMethodError => e
  puts e.message
end
