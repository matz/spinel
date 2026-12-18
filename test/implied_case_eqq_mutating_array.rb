# A matcher that takes a general Array must see the caller's storage.
class Matcher
  #: (Array[untyped]) -> bool
  def ===(a)
    a << 2
    true
  end
end
a = [1]
p(case a; when Matcher.new then :hit; else :miss; end)
p a
