# A value typed as a box (an Integer or a Float a block takes from a
# yield) pushed into another Array leaves the join of two subclasses in
# place; one pushed into the joined Array itself boxes it.
class Est
  def initialize(n) = @n = n
  def fit = @n * 2
  def to_s = "E#{@n}"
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
    @members
  end
end
def get(t, i)
  case t
  when :i then i
  when :f then i * 0.5
  end
end
def each(t, n)
  n.times { |i| yield i, get(t, i) }
end
def values(t)
  acc = []
  each(t, 3) { |_o, v| acc << v }
  acc
end
class Mixed
  def initialize(k) = @k = k
  def make(i) = @k == 0 ? Reg.new(i) : Cls.new(i)
  def build(t)
    @all = []
    2.times { |i| @all << make(i) }
    each(t, 2) { |_o, v| @all << v }
    @all
  end
end
p values(:i), values(:f)
p Team.new(0).build(3).map(&:fit) + Team.new(1).build(2).map(&:fit)
p Mixed.new(0).build(:i).map(&:to_s)
p Mixed.new(1).build(:f).map(&:to_s)
