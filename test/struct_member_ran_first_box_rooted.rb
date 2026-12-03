# spinel: gc-stress
# A Struct or Data member whose value runs first, a variable read ahead of
# an argument that assigns it (`S.new(r, (r = s))`), is a temp, and its box
# for a poly member copies a Rational, Complex or Range into a new cell. The
# cell is rooted: another member's box collected it.
S = Struct.new(:a, :b)
S3 = Struct.new(:a, :b, :c)
D3 = Data.define(:a, :b, :c)
S.new("a", 1); S3.new("a", 1, 2); D3.new(a: 1, b: 2, c: "x")
s = Rational(3, 7)
t = Rational(5, 9)
c = Complex(1, 2)
i = 0
x = []
while i < 30
  r = Rational(-1, 4)
  x = [S.new(r, (r = s)).to_a]
  r = Rational(-1, 4)
  x << S3.new(r, (r = s), t).to_a
  r = Rational(-1, 4)
  x << S3.new(t, r, (r = s)).to_a
  r = Rational(-1, 4)
  x << D3.new(r, (r = s), c).to_h
  i += 1
end
x.each { |v| p v }
