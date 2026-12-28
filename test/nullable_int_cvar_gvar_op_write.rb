# Regression test for nullable_int_value_for refactoring and
# class/global/constant &&= and ||= nullability tracking.

class CvarOps
  def self.run_all
    h = { a: 1 }
    @@x = nil
    r1 = (@@x &&= 2)
    @@y = nil
    r2 = (@@y ||= h[:miss])
    @@y = 5
    @@z = 10
    r3 = (@@z &&= 20)
    [r1, r2, r3, @@x, @@y, @@z]
  end
end

$g1 = nil
h = { a: 1 }
rg1 = ($g1 ||= h[:miss])
$g1 = 7

$g2 = nil
rg2 = ($g2 &&= 9)
$g2 = 11

class AttrBox
  attr_reader :x, :f
  def initialize(x, f)
    @x = x
    @f = f
  end
  def read_bare
    [x.nil?, x, f.nil?, f]
  end
  def read_explicit
    [self.x.nil?, self.x, self.f.nil?, self.f]
  end
end

p CvarOps.run_all
p [rg1, $g1, rg2, $g2]
b1 = AttrBox.new(nil, nil)
b2 = AttrBox.new(42, 3.5)
p [b1.read_bare, b1.read_explicit, b2.read_bare, b2.read_explicit]

SExtra = Struct.new(:a) do
  attr_reader :extra
  def set(x)
    @extra = x
  end
  def read_bare_extra
    [extra.nil?, extra]
  end
end
se = SExtra.new(1)
ex0 = se.extra
p [ex0.nil?, ex0, se.read_bare_extra]
se.set(2.5)
p [se.extra, se.read_bare_extra]

SAlloc = Struct.new(:f, :n) do
  def read_bare_members
    [f.nil?, f, n.nil?, n]
  end
end
SAlloc.new(1.5, 7)
sa = SAlloc.allocate
xf = sa.f
xn = sa.n
p [xf.nil?, xf, xn.nil?, xn, sa.read_bare_members]
