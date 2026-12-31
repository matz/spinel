# A String or Symbol that spells a class's name is no value of the class: an
# error message and a label leave it out of reach of `@k.new(v)`, whose String
# no initialize takes: @n and x stay Integers.
class Maker
  def initialize(k) = @k = k
  def make(v) = @k.new(v)
end
class Base
  def initialize(n) = @n = n
end
class Forest < Base
  def advance(x) = (x * 31 + @n) & 1048575
end
class Learner < Base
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
def check(v) = v.is_a?(Integer) ? v : raise(TypeError, "expected Integer or ::Forest")
begin
  check("x")
rescue TypeError => e
  puts e.message
end
p({ "kind" => "Learner", :Forest => 1, "Base" => 2 })
h = Holder.new(ARGV.empty? ? Forest.new(3) : Learner.new(4))
x = 1
1000.times { x = h.model.advance(x) }
p x
