# String#<=> of a program object that is no String asks the object's <=>
# the other way and turns its sign round (nil stays nil), on a String known
# only at run time too; an object with to_str and no <=> compares as that
# String, and one with neither answers nil.
class Box
  def initialize(v) = @v = v
  def v = @v
end
Box.new("emi") if ARGV.size > 99
class Q
  def <=>(other) = -3
end
class N
  def <=>(other) = nil
end
class TS
  def to_str = "b"
end
class Plain; end
s = ["a", 1][0]
p(s <=> Box.new(Q.new).v)
p(s <=> Q.new)
p("a" <=> Q.new)
q = [Q.new, 1][0]
p("a" <=> q)
p(s <=> q)
p(s <=> [N.new, 1][0])
p(s <=> [TS.new, 1][0])
p(s <=> [Plain.new, 1][0])
p([s, "c", "b"].sort)
