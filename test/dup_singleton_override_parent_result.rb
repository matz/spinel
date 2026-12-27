# A #dup of an object with a singleton override answers the class's own
# method, whose result reaches the calls made on it.
class Val
  attr_reader :x
  def initialize(x) = (@x = x)
end

class Base
  def bar = (k = Val; k = nil if ARGV.size > 99; k).new(7)
end

sg = Base.new
def sg.bar; end
d = sg.dup
p Base.new.bar&.x
p sg.bar&.x
p d.bar&.x
p d.bar.x + 1

# a call that comes before the singleton def runs takes the class's method
o = Base.new
r = []
2.times do |i|
  r << o.bar&.x
  def o.bar; end if i == 0
end
p r
