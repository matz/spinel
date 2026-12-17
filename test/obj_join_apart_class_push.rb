# An object of a class apart from a join (neither below the join's class
# nor above it) pushed into another Array leaves the join in place; one
# pushed into the joined Array itself boxes it.
class Est
  def initialize(n) = @n = n
  def fit = @n * 2
  def kind = "est"
end
class Reg < Est
end
class Cls < Est
end
class Scored
  def initialize(s) = @s = s
  def fit = @s
  def kind = "scored"
end
class Team
  def initialize(k) = @k = k
  def make(i) = @k == 0 ? Reg.new(i) : Cls.new(i)
  def build(n)
    @members = []
    n.times { |i| @members << make(i) }
    @members
  end
end
class Mixed
  def initialize(k) = @k = k
  def make(i) = @k == 0 ? Reg.new(i) : Cls.new(i)
  def build(extra)
    @all = []
    2.times { |i| @all << make(i) }
    @all << extra[0]
    @all
  end
end
feats = [Scored.new(7), Scored.new(9)]
idx = [1, 0]
out = []
idx.length.times { |i| out << feats[idx[i]] }
p out.map(&:fit)
p Team.new(0).build(3).map(&:fit) + Team.new(1).build(2).map(&:fit)
p Mixed.new(0).build(feats).map(&:kind)
p Mixed.new(1).build(feats).map(&:fit)
