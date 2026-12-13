# A Range of Strings elsewhere in the program does not refuse the aliased
# builtin % on a boxed receiver that only holds numeric Ranges.
class Range
  alias pct_b %

  def %(o) = pct_b(o)
end

def build(flag) = flag ? (1..9) : "x"

q = build(true)
p((q % 3).to_a) if q.is_a?(Range)

mixed = rand < 2 ? 1.0..2.0 : "s"
p((mixed % 0.5).to_a) if mixed.is_a?(Range)

words = ("a".."c").to_a
p words
