# spinel: gc-stress
# The two Structs of a compare are held while the program's == of their members allocates.
class Integer
  def ==(o)
    s = (1..60).map { |i| "x" * i }
    s.size > 3
  end
end
S = Struct.new(:a, :b, :c)
D = Data.define(:a, :b)
F = Struct.new(:x, :y, :z)
def mk(n, k) = S.new(n + 1, n + 2, "s" * (k + 1))
def md(n, k) = D.new(a: n, b: ["d" * k, "e"])
def mf(n, k) = F.new(1.5, n, "f" * (k + 1))
r = [0] * 5
20.times do |i|
  s = mk(i, i); d = md(i, i); f = mf(i, i)
  r[0] += 1 if mk(i + 9, i) == s
  r[1] += 1 if md(i + 9, i) == d
  r[2] += 1 if mf(i + 9, i) == f
  r[3] += 1 if mk(i + 9, i) != s
  r[4] += 1 if s == mk(i + 9, i)
end
p r
def mx(n, k) = k < 90 ? mk(n, k) : 7
q = 0
20.times { |i| q += 1 if mx(i + 9, i) == mx(i, i); q += 1 if [mk(i + 9, i)] == [mk(i, i)]; q += 1 if [mk(i, i)].include?(mk(i + 9, i)) }
p q
