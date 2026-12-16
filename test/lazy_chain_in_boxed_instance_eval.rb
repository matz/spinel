# A lazy chain held in a local and forced in an instance_eval block on a
# receiver of more than one type reads the self it was built under.
class Box
  def initialize; @k = 100; end
end
class Bag; end
@k = 3
lz = (1..2).lazy.map { |i| @k }
b = [Box.new, "s"][0]
p b.instance_eval { lz.to_a }
p b.instance_eval { lz.first }
p [Box.new, 1][0].instance_eval { lz.to_a }
p [Box.new, Bag.new][0].instance_eval { lz.to_a }
p ["s", 1][0].instance_eval { lz.to_a }
s = (1..2).lazy.map { |i| [self, @k] }
p b.instance_eval { s.to_a }
def id(x) = x
id("s") if ARGV.size > 99
class Maker
  def initialize; @k = 2; end
  def self.go
    @k = 5
    lz = (1..3).lazy.map { |i| i * @k }
    [Box.new, "s"][0].instance_eval { lz.to_a }
  end
  def go
    lz = (1..3).lazy.map { |i| i * @k }
    id(Box.new).instance_eval { lz.to_a }
  end
end
p Maker.go
p Maker.new.go
