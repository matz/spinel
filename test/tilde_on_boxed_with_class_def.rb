# ~ on a value whose class only the run time knows, where a class of the program defines it: its answer is no Integer.
class Mask
  attr_reader :v
  def initialize(v) = @v = v
  def ~ = Mask.new(~@v)
end
class P
  def initialize = @flags = 5
  def flag(bit, on)
    @flags = on ? (@flags | bit) : (@flags & ~bit)
  end
end
def inv(x) = ~x
q = P.new
p q.flag(2, true), q.flag(4, false)
[1, Mask.new(3), 2**70].each { |x| r = ~x; p(Mask === r ? r.v : r) }
r = inv(6); p r
r = inv(Mask.new(9)); p r.v
y = [1, Mask.new(4)].last
p((~y).v)
begin
  p ~[1, "s"].last
rescue NoMethodError => e
  puts e.message
end
