# A class method that takes a block parameter and runs nothing defines
# nothing: a call of it leaves the versions of initialize where the
# record has them, so a construction between two defs of initialize runs
# the first.
class R
  def initialize(a, b = self.class)
  end
  attr_reader :a
end
pr = proc { |r| p [:pr, r.a] }
p R.new(3, &pr).a
class S
  def initialize(a, b = nil, &k)
    @a = a
  end
  attr_reader :a
  def self.make(x, &blk)
  end
  def self.made(x, &blk) = new(x, &blk).a
end
S.make(1)
p S.made(2)
class S
  if false then attr_accessor :size end
  def initialize(a, b = self.class)
  end
end
p S.made(4)
