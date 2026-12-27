# spinel: int64
# A class's own upto leaves String#upto and Integer#upto to a boxed
# receiver of another class.
class K
  def upto(a) = "K #{a}"
end

vals = ["a", 1, K.new]
z = vals[ARGV.size]
n = vals[ARGV.size + 1]
k = vals[ARGV.size + 2]

z.upto("c") { |x| print x }
puts
p z.upto("d").to_a
p z.upto("c", true).to_a
n.upto(3) { |x| print x + 1 }
puts
p n.upto(3).to_a
p k.upto(5)

r = z.upto("b") { |x| }
p r
p n.upto(2) { |x| }

got = []
[z, n].each { |v| v.upto(v.is_a?(String) ? "c" : 3) { |x| got << x } }
p got

begin
  n.upto("c") { }
rescue ArgumentError => e
  p e.class
end
begin
  :s.to_proc.upto("c") { }
rescue NoMethodError => e
  p e.name
end
p z.upto("e") { |x| break x * 2 if x == "c" }

class D
  def downto(a) = "D #{a}"
end
w = [10**20, D.new][ARGV.size]
w.downto(10**20 - 2) { |x| puts x }
p [3, D.new][ARGV.size].downto(1).to_a

# a limit that is no number raises when the Enumerator is walked
[[1, D.new][ARGV.size], [10**20, D.new][ARGV.size]].each do |r|
  e = r.downto("c")
  p e.class
  begin
    e.each { }
  rescue ArgumentError => x
    p x.message
  end
  begin
    r.downto("c") { }
  rescue ArgumentError => x
    p x.message
  end
end
u = [1, K.new][ARGV.size].upto("c")
p u.class
begin
  u.to_a
rescue ArgumentError => x
  p x.message
end

# ...and is labeled with the call, and its size raises too
m = [1, K.new][ARGV.size]
e = m.upto("c")
p e, e.with_index
[-> { e.size }, -> { m.upto(nil).size }, -> { e.with_index.size }].each do |f|
  begin
    p f.call
  rescue ArgumentError => x
    p x.message
  end
end

# a Rational limit past 64 bits is a number
q = [Rational(200000000000000000001, 100000000000000000000), K.new][ARGV.size]
p m.upto(q).to_a

# a Rational limit past 64 bits is floored going up and ceiled going down
q = [Rational(250000000000000000001, 100000000000000000000), K.new][ARGV.size]
n = [Rational(-250000000000000000001, 100000000000000000000), K.new][ARGV.size]
h = [Rational(10**40 + 1, 3), K.new][ARGV.size]
o = [3, K.new][ARGV.size]
p o.downto(q).to_a, m.upto(n).to_a, o.downto(n).to_a
o.downto(q) { |x| p x }
p o.downto(h).size, o.downto(h).to_a, o.upto(h).first(3)
o.downto(h) { |x| p x }

# a limit past the word behind the counter walks nothing, from the word's end too
x = [9223372036854775807, K.new][ARGV.size]
y = [-9223372036854775807 - 1, K.new][ARGV.size]
[Rational(10**40 + 1, 3), 10**40].each do |far|
  hi = [far, K.new][ARGV.size]
  lo = [-far, K.new][ARGV.size]
  p x.downto(hi).size, x.downto(hi).to_a, y.upto(lo).size, y.upto(lo).to_a
  x.downto(hi) { |v| p v }
  y.upto(lo) { |v| p v }
  p o.downto(hi).first(2), o.upto(lo).first(2), o.upto(hi).first(2), o.downto(lo).first(2)
end

# a walk toward a limit past the word goes on in Bignums
a = [9223372036854775806, K.new][ARGV.size]
b = [-9223372036854775807, K.new][ARGV.size]
big = [10**20, K.new][ARGV.size]
neg = [-(10**20), K.new][ARGV.size]
[Rational(10**40 + 1, 3), 10**40, Float::INFINITY].each do |far|
  hi = [far, "c", K.new][ARGV.size]
  lo = [-far, K.new][ARGV.size]
  p a.upto(hi).first(3), b.downto(lo).first(3)
  p big.upto(hi).first(3), neg.downto(lo).first(3)
  c = 0
  a.upto(hi) { |v| p v; c += 1; break if c == 3 }
  c = 0
  big.upto(hi) { |v| p v; c += 1; break if c == 3 }
end

# a Bignum receiver takes a Rational limit
q = [Rational(200000000000000000005, 2), "c", K.new][ARGV.size]
p big.upto(q).to_a, big.upto(q).size
big.upto(q) { |v| p v }

# a Bignum receiver walking back into the word, and a count of 2**63
def box(v) = [v, :z, 1.5][0]
p box(2**63).downto(box(1)).first(2)
p box(2**63).downto(box(1)).with_index.first(2)
e = box(2**63).downto(box(1)); p e.next, e.next
p box(2**63).downto(1).first(2)
box(2**63).downto(box(1)) { |x| p x; break if x < 2**63 }
p box(2**63).downto(box(2**63-1)).size
p box(0).upto(box(5)).size

# an upto ends at the floor of a Rational limit and a downto at its ceiling,
# past the word or inside it
x = [9223372036854775807, K.new][ARGV.size]
y = [-9223372036854775807 - 1, K.new][ARGV.size]
[Rational(18446744073709551615, 2), Rational(18446744073709551613, 2)].each do |f|
  h = [f, K.new][ARGV.size]
  p x.downto(h).to_a, x.downto(h).size, x.downto(h).first(2)
  x.downto(h) { |v| p v }
  p x.upto(h).first(2)
  c = 0
  x.upto(h) { |v| p v; c += 1; break if c == 2 }
end
[Rational(-18446744073709551617, 2), Rational(-18446744073709551615, 2)].each do |f|
  l = [f, K.new][ARGV.size]
  p y.upto(l).to_a, y.upto(l).size, y.upto(l).first(2)
  y.upto(l) { |v| p v }
  p y.downto(l).first(2)
  c = 0
  y.downto(l) { |v| p v; c += 1; break if c == 2 }
end

# a blockless downto beside a class's own is one Enumerator
r = [3, D.new][ARGV.size]
e = r.downto("c")
p e.class, e
