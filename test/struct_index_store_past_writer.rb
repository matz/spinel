# Struct#[]= stores the member, not through a writer the class gives it
S = Struct.new(:n, :m) do
  def n=(v)
    self[:n] = v * 10
  end
  def m=(v)
    puts "m= #{v.inspect}"
    self[1] = [v]
  end
  def bump = self[:n] += 1
  def both(a, b)
    self[:n], self["m"] = a, b
  end
  def maybe = self[:m] ||= :dflt
end
s = S.new(1, nil)
s.n = 3
p s[:n], s.n, s.to_a
s[:n] = 5
s["n"] += 2
s[0] -= 1
p s.n, s.bump, s.n
p s.maybe, s.m
s.m = 4
p s.m, s.both(8, 9), s
s.n, s[:m] = 1, 2
p s
class T < Struct.new(:n)
  def n=(v)
    super(v + 1)
  end
end
t = T.new(1)
t.n = 3
t[:n] = 9 if t.n == 4
p t.n, t[:n]
U = Struct.new(:q)
u = U.new(1)
def u.q=(v)
  self[:q] = v.to_s
end
u.q = 4
p u.q
u[:q] = :sym
p u.q
class P2 < Struct.new(:a)
  private :a=
  def set(v) = self[:a] = v
end
q = P2.new(1)
q.set(2)
q[:a] = 3 if q.a == 2
p q.a
begin
  q.a = 4
rescue NoMethodError => e
  puts e.message
end
