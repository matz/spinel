# A method a program adds to Numeric runs on a Rational and a Complex, and a
# method of Object or Numeric that yields runs on a value of a builtin class.
class Object
  def spell(*c) = [to_s, c, yield(1)]
  def hand(&b) = b.call(self)
  def level = to_s
  def rank = :object
end
class Numeric
  def pair(a = "d", *r, k: 0) = [self, a, r, k]
  def level = [super, 1]
  def twice = self + self
  def each_part = [yield(self), 2]
  def rank = :numeric
  def real? = :real
  def positive? = :positive
  private def hidden = 1
end

r = 3r
c = 2i
p r.pair, r.pair(1), c.pair(:x, 2, k: 3)
p 5.pair, 5.pair(nil), 1.5.pair("s"), (10**30).pair(2)
p r.level, c.level, 5.level
p r.twice, c.twice, (r + 1).twice
p r.each_part { |x| x * 2 }, c.each_part { |x| x + 1 }
p c.rank, 5.rank, :a.rank
p r.send(:pair, 4), c.respond_to?(:pair), r.method(:pair).call(6)
p r.send(:hidden)

p r.spell(1, 2) { |x| x + 1 }, c.spell { |x| x }
p (1.0..2.0).spell(1) { |x| x }, ("a".."c").hand { |x| x.to_s }
p r.hand { |x| x + 1 }, r.hand(&:to_s)
p [1, 2].each.hand { |e| e.next }

[3r, 2i, 5, 1.5].each { |v| p v.pair(1), v.spell(0) { |x| x }, v.level }

# The receiver's box is held while the arguments are made.
r2 = 7r
p r2.spell("a" * 3, [1]) { |x| x }, c.spell("b" * 3) { |x| x }, r2.pair("c" * 3, "d" * 3), (1..2).spell("e" * 3) { |x| x }
