# An Array whose elements are of different subclasses of one class is an Array of that class, where every use of an
# element is one the class holds for; and one of any value otherwise, with the same answers

class Shape
  def initialize(n = 1) = @n = n
  attr_reader :n
  def kind = :base
  def take(a) = a.size
end
class Wide < Shape
  def kind = :w
  def val = 1
  def take(a) = a[0]
end
class Curved < Shape
  def initialize(s) = (super(s.size); @s = s)
  def kind = @s
  def val = "s"
  def take(a) = (a << nil; a.size)
end
SHAPES = [Shape.new]
SHAPES.pop
SHAPES << Wide.new
SHAPES << Curved.new("qq")
SHAPES << Shape.new(3)
p SHAPES.map { |x| x.class }, SHAPES.map { |x| x.kind }
SHAPES.each { |x| p [x.n, x.kind] }
b = [Wide.new, Curved.new("z")]
p SHAPES.map { |x| x.take(b).class }, b.size

# in an ivar, each element with children of its own
class Node
  attr_reader :kids, :v
  def initialize(v) = (@v = v; @kids = [])
  def add(k) = (@kids << k; self)
  def sum = @kids.sum { |k| k.sum } + @v
end
class Leaf < Node
  def sum = @v * 10
end
class Tag < Node
  def sum = super + 1
end
r = Node.new(1).add(Leaf.new(2)).add(Tag.new(3).add(Leaf.new(4)))
p r.sum, r.kids.map { |k| k.v }

# uses the parent does not hold for: a method only the subclasses have, a case, a hash key, an element of no class of
# the family, an == of a subclass's own

class Sh0
  def initialize(n = 1) = @n = n
  attr_reader :n
  def kind = :base
  def take(a) = a.size
end
class Wd0 < Sh0
  def kind = :w
  def val = 1
  def take(a) = a[0]
end
class Cv0 < Sh0
  def initialize(s) = (super(s.size); @s = s)
  def kind = @s
  def val = "s"
  def take(a) = (a << nil; a.size)
end
A0 = [Wd0.new]
A0 << Cv0.new("qq")
p A0.map { |x| x.val rescue $!.class }

class Sh1
  def initialize(n = 1) = @n = n
  attr_reader :n
  def kind = :base
  def take(a) = a.size
end
class Wd1 < Sh1
  def kind = :w
  def val = 1
  def take(a) = a[0]
end
class Cv1 < Sh1
  def initialize(s) = (super(s.size); @s = s)
  def kind = @s
  def val = "s"
  def take(a) = (a << nil; a.size)
end
A1 = [Wd1.new]
A1 << Cv1.new("qq")
case A1[0]
when Cv1 then p :c
when Wd1 then p :w
end

class Sh2
  def initialize(n = 1) = @n = n
  attr_reader :n
  def kind = :base
  def take(a) = a.size
end
class Wd2 < Sh2
  def kind = :w
  def val = 1
  def take(a) = a[0]
end
class Cv2 < Sh2
  def initialize(s) = (super(s.size); @s = s)
  def kind = @s
  def val = "s"
  def take(a) = (a << nil; a.size)
end
A2 = [Wd2.new]
A2 << Cv2.new("qq")
h = {A2[0] => 1}
p h[A2[0]], A2.include?(A2[1]), A2.index(A2[1])

class Sh3
  def initialize(n = 1) = @n = n
  attr_reader :n
  def kind = :base
  def take(a) = a.size
end
class Wd3 < Sh3
  def kind = :w
  def val = 1
  def take(a) = a[0]
end
class Cv3 < Sh3
  def initialize(s) = (super(s.size); @s = s)
  def kind = @s
  def val = "s"
  def take(a) = (a << nil; a.size)
end
A3 = [Wd3.new]
A3 << Cv3.new("qq")
A3 << 3
p A3.last, A3[0].kind

class Sh4
  def initialize(n = 1) = @n = n
  attr_reader :n
  def kind = :base
  def take(a) = a.size
end
class Wd4 < Sh4
  def kind = :w
  def val = 1
  def take(a) = a[0]
end
class Cv4 < Sh4
  def initialize(s) = (super(s.size); @s = s)
  def kind = @s
  def val = "s"
  def take(a) = (a << nil; a.size)
end
A4 = [Wd4.new]
A4 << Cv4.new("qq")
class Cv4; def ==(o) = true; end
p A4.index(5), A4.include?(A4[1])

class Sh5
  def initialize(n = 1) = @n = n
  attr_reader :n
  def kind = :base
  def take(a) = a.size
end
class Wd5 < Sh5
  def kind = :w
  def val = 1
  def take(a) = a[0]
end
class Cv5 < Sh5
  def initialize(s) = (super(s.size); @s = s)
  def kind = @s
  def val = "s"
  def take(a) = (a << nil; a.size)
end
A5 = [Wd5.new]
A5 << Cv5.new("qq")
class Wd5; def to_s = "W!"; end
puts A5[0], "#{A5[0]}"

class Sh6
  def initialize(n = 1) = @n = n
  attr_reader :n
  def kind = :base
  def take(a) = a.size
end
class Wd6 < Sh6
  def kind = :w
  def val = 1
  def take(a) = a[0]
end
class Cv6 < Sh6
  def initialize(s) = (super(s.size); @s = s)
  def kind = @s
  def val = "s"
  def take(a) = (a << nil; a.size)
end
A6 = [Wd6.new]
A6 << Cv6.new("qq")
A6 << nil
A6.each { |x| p(x ? x.kind : nil) }
p A6.compact.size, A6.index(nil)

class Sh7
  def initialize(n = 1) = @n = n
  attr_reader :n
  def kind = :base
  def take(a) = a.size
end
class Wd7 < Sh7
  def kind = :w
  def val = 1
  def take(a) = a[0]
end
class Cv7 < Sh7
  def initialize(s) = (super(s.size); @s = s)
  def kind = @s
  def val = "s"
  def take(a) = (a << nil; a.size)
end
A7 = [Wd7.new]
A7 << Cv7.new("qq")
y = A7[1]
y = 3 if y.n == 2
p y

# literals of each subclass's objects, and of several, handed to one parameter
class Mig
  def initialize(n = 0) = @n = n
  def version = 1
end
class Qm < Mig
  def version = 7
end
class Rm < Mig
  def version = @n
end
def versions(ms) = ms.map { |m| m.version }
p versions([Qm.new]), versions([Mig.new]), versions([Qm.new, Rm.new(3)]), versions([])
def total(a = [Qm.new]) = a.sum { |x| x.version }
p total, total([Rm.new(9)]), total([Mig.new, Qm.new])
def add_down(l, d) = d == 0 ? l : add_down(l + [d.even? ? Qm.new : Rm.new(d)], d - 1)
p add_down([Mig.new], 2).map { |x| x.version }
