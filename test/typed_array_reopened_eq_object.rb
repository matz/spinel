# spinel: gc-stress
# A user object looked up in a typed Integer or Float Array, in a program that
# redefines Integer#== and Float#==: the redefined method is asked of each
# element, and the object's own == only where that method asks it.
class P
  def ==(o) = o == 2
end
class Near
  include Comparable
  def <=>(other) = 1 <=> other
end
class Marked; end
class Integer
  def ==(o) = equal?(o) || (o.is_a?(Marked) && equal?(2))
end
class Float
  def ==(o) = o.is_a?(Marked) || o.is_a?(P)
end

p [1, 2].include?(P.new), [1, 2, 3].count(Near.new), [1, 2, 3].index(P.new)
p [1, 2].include?(Marked.new), [1, 2, 3, 2].count(Marked.new), [3, 4].member?(Marked.new)
p [1, 2, 3].index(Marked.new), [1, 2, 3].find_index(Marked.new), [2, 1, 2].rindex(Marked.new)
p [1, 2, 3].delete(Marked.new), [1, 3].delete(Marked.new)
p [1.5, 2.5].include?(P.new), [1.5, 2.5].count(Marked.new), [1.5, 2.5].index(Near.new)
