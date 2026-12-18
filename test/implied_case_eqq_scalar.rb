class Strict
  #: (Integer) -> bool
  def self.===(x) = x == 3
end
p Strict.===(0)
# The boxed element must go through the annotated matcher.
p(case [3, 5]; in [Strict, _] then :yes; else :no; end)

# Strict is reachable in this program but cannot be this matcher.
#: (Integer?) -> Symbol
def check(x)
  k = String
  case x; when k then :hit; else :miss; end
end
p check(nil), check(0)
