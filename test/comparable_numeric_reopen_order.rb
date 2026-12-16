# A method the program adds to both Comparable and Numeric: an Integer or a
# Float answers Numeric's, which its lookup reaches first
module Comparable
  def kind = "cmp"
  def only_cmp = "c"
end
class Numeric
  def kind = "num"
end
p 1.kind
p 2.5.kind
p [1, "a"][0].kind
def pick(v) = v.kind
p pick(1)
p 1.only_cmp, 2.5.only_cmp
p (2**70).kind
