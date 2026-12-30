# A constant that holds a builtin class inside another one, in a program with
# a class of its own of the same last name.
class Chain
  def n = 1
end
module Mine
  class Stat
    def initialize(x) = @x = x
    def x = @x
  end
  class Product; end
end
module Other
  Stat = 5
end
Ch = Enumerator::Chain
Sf = File::Stat
Pr = Enumerator::Product
c = [1].each + [2]
p Ch, Ch.name, Ch == Enumerator::Chain, Ch.equal?(Chain), c.class == Ch
p Ch === c, c.is_a?(Ch), c.instance_of?(Ch), Ch === Chain.new, Chain === c
def kind(x)
  case x
  when Ch then "chain"
  when Chain then "mine #{x.n}"
  else "other"
  end
end
p kind(c), kind(Chain.new), kind(3)
p Ch.new([1], [2]).to_a, Pr.new([1], [2]).to_a
s = Sf.new("/")
p Sf, s.directory?, s.class, Sf === s, Mine::Stat === s, Sf === Mine::Stat.new(1)
p Mine::Stat.new(3).x, Other::Stat, Pr === Mine::Product.new
module W
  class Chain; end
  Cn = Enumerator::Chain
  p Cn == Chain, Chain.name
  def self.f = [Cn.new([2]).to_a, Cn === Chain.new, Chain === Chain.new]
end
p W.f, W::Cn, W::Cn.new([3]).to_a
