# A constant alias whose value an ancestor may hold: in D, `MatchData` reads Mx::MatchData through the include,
# so `class MD` reopens that class, and Array() of a MatchData still gives its captures.
module Mx
  class MatchData; end
end
class D
  include Mx
  MD = MatchData
  class MD
    def to_a = [:k]
  end
end
p Array("ab".match(/a/))
p D::MD.new.to_a

# A write in a plain `begin` (no rescue) always runs: `R = Own` hides `R = Range`, so `class R` reopens Own.
class Own; end
$VERBOSE = nil
R = Range
begin
  R = Own
end
class R; def to_a = [:own]; end
def f(v) = [*v]
p f(1..3)
p R.new.to_a

# A write in an ensure always runs too.
S = Range
begin
  0
ensure
  S = Own
end
p [*(4..5)]
