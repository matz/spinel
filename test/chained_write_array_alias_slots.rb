# A chained write `@a = @b = []` gives both names the one Array, when the
# other name may also hold an Array of another element kind
class Owner
  def initialize
    @b = []
    @b.push("y")
  end
  def reset
    @a = [1, 2] if ARGV.size > 99
    @a = @b = []
  end
  def check
    @a.push("z")
    p @b
    p @a.equal?(@b)
  end
end
o = Owner.new
o.reset
o.check

$g = [1.5] if ARGV.size > 99
$h = []
$h.push(:s)
$g = $h = []
$g.push(:t)
p $h

a = [1, 2]
b = ["y"]
a = b = [] if ARGV.size < 99
a.push("z")
p b

class Holder
  @@c = []
  def self.run
    @@c.push("w")
    @d = [3] if ARGV.size > 99
    @d = @@c = []
    @d.push("v")
    p @@c
  end
end
Holder.run
class Pair
  def reset
    @a = [1, 2] if ARGV.size > 99
    @a = @b = [1]
    @b.push("s") if ARGV.size < 99
  end
  def check
    @a.push(2.5)
    p @b, @a
    x = (@c = [7])
    @c.push(:q) if ARGV.size < 99
    x.push(8)
    p @c, x
  end
end
o = Pair.new
o.reset
o.check
$b = nil
$a = [3]
$a = $b = [1]
$b.push(:z) if ARGV.size < 99
$a.push(4)
p $b
y = ($e = [1, 2])
y.push(3)
p $e
