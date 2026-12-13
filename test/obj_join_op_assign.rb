# An `op=` on a variable or an attribute holding objects of two subclasses,
# whose operator the classes define: the write stores the operator's
# answer, which a subclass's override picks and which may be the other
# subclass. Each case has its own classes, so no case widens another's
# slots.

# an @ivar, the base's operator answering the other subclass
class IBase
  def tag = "base"
  def +(o) = IB.new
end
class IA < IBase; def tag = "ia"; end
class IB < IBase; def tag = "ib"; end
class IBox
  def initialize(f) = @v = (f ? IA.new : IB.new)
  def add = (@v += 1)
  def add_s
    @v += 1
    @v.tag
  end
end
[true, false].each do |f|
  b = IBox.new(f)
  puts b.add.tag
  puts b.add_s
end

# a local, one subclass overriding the operator
class LBase
  def tag = "base"
  def +(o) = LB.new
end
class LA < LBase
  def tag = "la"
  def +(o) = LA.new
end
class LB < LBase; def tag = "lb"; end
[true, false].each do |f|
  x = f ? LA.new : LB.new
  x += 1
  puts x.tag
end

# a @@cvar and a $global
class CBase
  def tag = "base"
  def +(o) = CB.new
end
class CA < CBase; def tag = "ca"; end
class CB < CBase; def tag = "cb"; end
class CBox
  @@v = CA.new
  def self.add = (@@v += 1)
end
puts CBox.add.tag
[CA.new, CB.new].each do |o|
  $gv = o
  $gv += 1
  puts $gv.tag
end

# an attribute, through a receiver and through self
class ABase
  def tag = "base"
  def +(o) = AB.new
end
class AA < ABase
  def tag = "aa"
  def +(o) = AA.new
end
class AB < ABase; def tag = "ab"; end
class ABox
  attr_accessor :v
  def initialize(f) = @v = (f ? AA.new : AB.new)
  def bump
    self.v += 1
    v.tag
  end
end
[true, false].each do |f|
  b = ABox.new(f)
  b.v += 1
  puts b.v.tag
  puts ABox.new(f).bump
end
