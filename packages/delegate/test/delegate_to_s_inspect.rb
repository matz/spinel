# A delegator's to_s and inspect are its target's: puts, interpolation and p
# show the target, for a String, an Array and an object of the program.
require "delegate"

class Pt
  def initialize(x) = @x = x
  def to_s = "pt#{@x}"
  def inspect = "#<Pt #{@x}>"
end

s = SimpleDelegator.new("bob")
puts s
puts "<#{s}>"
p s
p s.to_s
q = SimpleDelegator.new(Pt.new(3))
puts q
p q
p [s, q]
a = SimpleDelegator.new([1, 2])
puts a.to_s
p a
s.__setobj__("amy")
puts s
