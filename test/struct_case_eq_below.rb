# spinel: share
# `===` on a value whose class has no `==` of its own, where a class below has
# one: Kernel#=== asks the object's own `==`, the members for a Struct or Data
# value of the class itself, the program's method for one of the class below.

class Pt < Struct.new(:x); end
class AnyPt < Pt
  def ==(_o) = true
end
class Rec < Data.define(:x); end
class AnyRec < Rec
  def ==(_o) = true
end
class Plain; end
class AnyPlain < Plain
  def ==(_o) = true
end
class Err < StandardError; end
class AnyErr < Err
  def ==(_o) = true
end

p Pt.new(1) === Pt.new(1), Pt.new(1) === Pt.new(2), AnyPt.new(1) === Pt.new(2), Pt.new(2) === AnyPt.new(1)
p Rec.new(x: 1) === Rec.new(x: 1), Rec.new(x: 1) === Rec.new(x: 2), AnyRec.new(x: 1) === Rec.new(x: 2)
plain = Plain.new
p plain === plain, plain === Plain.new, AnyPlain.new === plain, plain === AnyPlain.new
p Err.new("a") === Err.new("a"), Err.new("a") === Err.new("b"), AnyErr.new("a") === Err.new("b")

# As a condition, negated, kept in a variable and sent by name.
a = Pt.new(1)
b = Pt.new(1)
puts(a === b ? "hit" : "miss")
puts "negated" unless !(a === b)
same = a === b
p same, a.send(:===, b), a.public_send(:===, Pt.new(2)), a.method(:===).call(b), a.method(:===).call(Pt.new(2))
puts(case a when b then "case hit" else "case miss" end)
puts(case a when Pt.new(2) then "case hit" else "case miss" end)

# Against an operand of another class, and one the value may be of either.
def matches(pattern, value) = pattern === value
all = [Pt.new(1), Pt.new(2), AnyPt.new(3), Rec.new(x: 1), 1, nil, "a"]
p all.map { |v| a === v }, all.map { |v| matches(a, v) }, all.map { |v| matches(AnyPt.new(1), v) }
p all.map { |v| matches(Rec.new(x: 1), v) }, all.map { |v| v === a }

# The methods that ask the pattern for each element.
pts = [Pt.new(1), Pt.new(2), Pt.new(1)]
p pts.grep(b).size, pts.grep(b) { |v| v.x }, pts.grep_v(b).map(&:x), pts.count { |v| b === v }
p pts.any?(b), pts.all?(b), pts.none?(b), pts.one?(Pt.new(2))
p pts.grep(AnyPt.new(9)).size, pts.grep_v(AnyPt.new(9)).size, [AnyPt.new(1), Pt.new(5)].grep(Pt.new(5)).size
p pts.slice_before(Pt.new(2)).map(&:size), pts.each.grep(b).size

# `eql?` still compares the members, and never asks the `==` below.
p Pt.new(1).eql?(Pt.new(1)), Pt.new(1).eql?(Pt.new(2)), Pt.new(1).eql?(Pt.new(1.0)), AnyPt.new(1).eql?(AnyPt.new(2))
