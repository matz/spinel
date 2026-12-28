# A write whose value the alias search does not read (a method's result) may hold any class:
# `class R` is read as master reads it, as the program's own class, so the splat is not refused.
$VERBOSE = nil
def pick = Integer
R = Range
R = pick
class R
  def to_a = [:x]
end
p [*(1..3)]
p 5.to_a
