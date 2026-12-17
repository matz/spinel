# An operator write on an element of a Float Array, an Integer Hash or a
# String Array leaves the join of two subclasses pushed into another Array
# in place: no element of those holds an object.
class Est
  def initialize(n) = @n = n
  def fit = @n * 2
end
class Reg < Est
end
class Cls < Est
end
class Team
  def initialize(k) = @k = k
  def make(i) = @k == 0 ? Reg.new(i) : Cls.new(i)
  def build(n)
    @members = []
    n.times { |i| @members << make(i) }
  end
  def total
    t = 0
    @members.each { |m| t += m.fit }
    t
  end
end
hr = [0.5, 1.5]
hr[1] += 2.0
counts = Hash.new(0)
%w[a b a].each { |w| counts[w] += 1 }
names = ["x", "y"]
names[0] += "z"
names[1] ||= "w"
a = Team.new(0); a.build(3)
b = Team.new(1); b.build(2)
p a.total + b.total
p hr, counts, names
