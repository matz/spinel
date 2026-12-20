# A program that mixes Comparable into Hash and gives it a <=>: between? and
# clamp, on a Hash typed or boxed, compare through that <=>, where they
# raised "comparison of Hash with Hash failed" or NoMethodError. Hash's own
# < and > stay its subset tests.
class Hash
  include Comparable
  def <=>(o) = size <=> o.size
end
a = {1 => 2}
e = {}
c = {1 => 1, 2 => 2}
p a.between?(e, c)
p a.between?(c, c)
p a.clamp(c, c)
p a.clamp(e, e)
p a > e
p a < c
p [c, a, e].max
p [c, a, e].sort
p [c, a, e].minmax
h = [a, 1][0]
p h.between?(e, c)
p({1 => 2, 3 => 4}.between?(e, {1 => 1}))
p h.clamp(c, c)
p h <=> c
p h > e
p((h.clamp(c, e) rescue $!.message))
