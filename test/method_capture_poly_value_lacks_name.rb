# `x.method(:name)` on a value of more than one type whose class lacks the
# method raises NameError, though a class of the program's own defines a
# method of that name.
x = [1, "s"].first
p((x.method(:upcase) rescue $!.class))
y = [nil, 1].first
p((y.method(:succ) rescue $!.class))
p((y.method(:succ) rescue $!.message))

class Q
  def upcase = :q
  def succ = :qs
end
class R
  def other = :r
end

z = [Q.new, 1].last
p((z.method(:upcase) rescue $!.class))
w = [nil, 1].first
begin
  m = w.method(:upcase)
  p m.call
rescue NameError => e
  p e.class
end
q = [Q.new, 1].first
p q.method(:upcase).call
s = ["str", 1].first
p s.method(:upcase).call
p s.respond_to?(:succ)
r = [R.new, Q.new].first
p((r.method(:upcase) rescue $!.class))
r2 = [R.new, Q.new].last
p r2.method(:upcase).call
S = Struct.new(:a)
v = [S.new(1), 2].first
p v.method(:to_a).call
o = [R.new, 1].first
p o.method(:frozen?).call
class C
  include Comparable
  def <=>(o) = 0
end
cv = [C.new, 1].first
p cv.method(:between?).call(1, 2)
