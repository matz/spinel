# spinel: share
# `==` and `!=` on a value typed as a class with no `==` of its own, where a
# class below defines, aliases or mixes one in: the object's own class decides.

class Pt < Struct.new(:x); end
class SameX < Pt
  def ==(o) = o.is_a?(Struct) && x.abs == o.x.abs
end
class Rec < Data.define(:x); end
class SameRec < Rec
  def ==(o) = o.is_a?(Data) && x.abs == o.x.abs
end
class Plain
  attr_reader :x
  def initialize(x) = @x = x
end
class SamePlain < Plain
  def ==(o) = o.is_a?(Plain) && x.abs == o.x.abs
end
module ByAbs
  def ==(o) = o.is_a?(Struct) && x.abs == o.x.abs
end
class Mixed < Pt
  include ByAbs
end
class Aliased < Pt
  def like?(o) = o.is_a?(Struct) && x.abs == o.x.abs
  alias == like?
end

def eq_pt(a, b) = a == b
def ne_pt(a, b) = a != b
def eq_rec(a, b) = a == b
def ne_rec(a, b) = a != b
def eq_plain(a, b) = a == b
def ne_plain(a, b) = a != b

p eq_pt(Pt.new(1), Pt.new(1)), eq_pt(Pt.new(1), Pt.new(-1)), eq_pt(SameX.new(1), Pt.new(-1)), eq_pt(Pt.new(1), SameX.new(-1))
p ne_pt(Pt.new(1), Pt.new(1)), ne_pt(Pt.new(1), Pt.new(-1)), ne_pt(SameX.new(1), Pt.new(-1)), ne_pt(Pt.new(1), SameX.new(-1))
p eq_pt(Mixed.new(1), Mixed.new(-1)), ne_pt(Mixed.new(1), Mixed.new(-1)), eq_pt(Aliased.new(1), Aliased.new(-1)), ne_pt(Aliased.new(1), Aliased.new(2))
p eq_rec(Rec.new(x: 1), Rec.new(x: 1)), eq_rec(Rec.new(x: 1), Rec.new(x: -1)), eq_rec(SameRec.new(x: 1), Rec.new(x: -1)), ne_rec(SameRec.new(x: 1), Rec.new(x: -1))
one = Plain.new(1)
p eq_plain(one, one), eq_plain(one, Plain.new(1)), eq_plain(SamePlain.new(1), Plain.new(-1)), ne_plain(SamePlain.new(1), Plain.new(-1)), ne_plain(one, Plain.new(1))

# A method of the class above, whose self may be of the class below.
class Pt
  def same?(o) = self == o
  def other?(o) = self != o
end
p Pt.new(1).same?(Pt.new(1)), SameX.new(1).same?(Pt.new(-1)), SameX.new(1).other?(Pt.new(-1)), Mixed.new(1).other?(Pt.new(-1)), Pt.new(1).other?(Pt.new(-1))

# The elements of a container ask it as well.
rows = [Pt.new(1), SameX.new(1), Mixed.new(1), Aliased.new(1)]
p rows.map { |r| r == Pt.new(-1) }, rows.map { |r| Pt.new(-1) == r }, rows.map { |r| r != Pt.new(-1) }
p rows.index(Pt.new(-1)), rows.include?(Pt.new(1)), rows == rows.map(&:dup)
