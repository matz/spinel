# A record class made by a call on a value that holds Struct or Data, whose
# singleton class the program opens.
class Box
  def initialize(v) = @v = v
  def v = @v
end
S = Box.new(Struct).v.new(:x)
class << S
  alias saved []
end
class S
  def self.private_class_method(a)
  end
  def twice = x * 2
end
p S.saved(1).x, S.saved(4).twice, S[2].x, S.name, S.superclass
def id(v) = v
class Holder
  D = id(Data).define(:q, :r)
  class << D
    alias saved []
    alias mem members
    def made(n) = new(n, n + 1)
  end
  def go = D.saved(1, 2)
end
p Holder.new.go, Holder::D.mem, Holder::D.made(3)
T = id(Struct).new(:a, :b) do
  def sum = a + b
end
class T
  class << self
    def zero = new(0, 0)
  end
end
p T.zero.sum, T.new(1, 2).sum
