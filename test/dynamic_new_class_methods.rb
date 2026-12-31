# A class method hands its class to nothing by being written: `def self.m` and
# `def K.m` leave the class out of reach of `@k.new(v)`, whose String no
# initialize takes: @n and x stay Integers.
class Maker
  def initialize(k) = @k = k
  def make(v) = @k.new(v)
end
class Base
  def self.kind = "base"
  def initialize(n) = @n = n
end
class Forest < Base
  def self.title = "forest #{limit}"
  def self.limit = 1048575
  def self.parse(s)
    raise ArgumentError, "no number" if s.empty?
    Integer(s)
  end
  def advance(x) = (x * 31 + @n) & 1048575
end
class Learner < Base
  def Learner.title = "learner"
  def advance(x) = (x * 17 + @n) & 1048575
end
class Holder
  def initialize(model) = @model = model
  attr_reader :model
end
Maker.new(Fiber[:plugin]).make("s") if ARGV.size > 5
def names(h)
  out = []
  h.each_key do |k|
    t = k.class
    out << t.name
  end
  out
end
p names({1 => 2, "a" => 3})
puts Base.kind, Forest.kind, Forest.title, Learner.title
p Forest.parse("12")
h = Holder.new(ARGV.empty? ? Forest.new(3) : Learner.new(4))
x = 1
1000.times { x = h.model.advance(x) }
p x
