# An object's own def over a method of Struct's, of Enumerable's or a member: the Struct's answers until the def has run, and for a dup.
S = Struct.new(:name, :n, :opt) do
  def label = "#{name}#{n}"
end
class Pt < Struct.new(:x, :y)
  def sum = x + y
  def to_a = super + [:pt]
end
K = Struct.new(:k, keyword_init: true)
s = S.new("a", 1)
p s.name, s.n, s.opt, s.label
def s.name = "own"
def s.n = 2.5
def s.opt = [1]
def s.n=(v)
  self[:n] = v * 10
end
p s.name, s.n, s.opt, s.label, s.to_a
s.n = 3
p s[:n], s.dup.name, s.dup.opt
t = s.dup
t.n = 4
p t.n
q = Pt.new(1, 2)
p q.x, q.to_a, q.sum, q.sort_by { |z| -z }, q.reduce(:+)
def q.x = 100
def q.to_a = [:own]
def q.sort_by = :sb
def q.reduce(a) = :red
def q.each_with_index = :ewi
p q.x, q.to_a, q.sum, q.sort_by, q.reduce(3), q.each_with_index
r = q.dup
p r.x, r.to_a, r.sum, r.sort_by { |z| -z }, r.reduce(:+)
k = K.new(k: 1)
p k.k, k.to_h, k.size
def k.k = 7
def k.to_h = :h
def k.size = 0
p k.k, k.to_h, k.size, k.dup.k, k.dup.to_h, k.dup.size
def ask(z) = [z.x, z.to_a]
p ask(q), ask(r), ask(Pt.new(5, 6))

S2 = Struct.new(:a, :b)
s2 = S2.new(1, 2)
p s2.to_a, s2.to_h, s2.members, s2.each { }.a, s2.values, s2.deconstruct, s2.size, s2[0], s2[:b], s2.dig(:a), s2.map { |x| x + 1 }
def s2.to_a = [0]
def s2.members = [:m]
def s2.size = 9
def s2.to_h = {}
p s2.to_a, s2.to_h, s2.members, s2.size, s2.values, s2.deconstruct
t2 = s2.dup
p t2.to_a, t2.to_h, t2.members, t2.size

S3 = Struct.new(:a, :b)
s3 = S3.new(3, 1)
p s3.map { |x| x }, s3.sort, s3.min, s3.include?(3), s3.each_pair.to_a, s3.select { |x| x > 1 }, s3.first(1)
def s3.map = :map
def s3.sort = :sort
def s3.min = :min
def s3.include?(x) = :inc
def s3.select = :sel
def s3.[](i) = :aref
def s3.[]=(i, v)
  :aset
end
p s3.map, s3.sort, s3.min, s3.include?(3), s3.select { |x| x > 1 }, s3[0]
s3[0] = 9
p s3.a
t3 = s3.dup
p t3.map { |x| x }, t3.sort, t3.min, t3.include?(3), t3.select { |x| x > 1 }, t3[0], (t3[0] = 5), t3.a

S4 = Struct.new(:a, :b)
s4 = S4.new(1, 2)
def s4.zork = 5
p s4 == S4.new(1, 2), s4.to_a, s4.a, s4.hash == S4.new(1, 2).hash, s4.eql?(S4.new(1, 2))
def s4.==(o) = 7
def s4.to_a = [0]
def s4.a = 9
def s4.hash = 11
def s4.eql?(o) = false
p s4 == S4.new(1, 2), s4.to_a, s4.a, s4.hash, s4.eql?(S4.new(1, 2))
