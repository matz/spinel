# A plain Integer parameter cannot receive nil as its zero payload.
class Matcher
  #: (Integer) -> bool
  def ===(x) = x == 0
end
#: (Integer?) -> Symbol
def check(x) = case x; when Matcher.new then :hit; else :miss; end
p check(nil), check(0)
