# spinel: share
# Removing Object#== with no Kernel#== falls back to identity for a
# boxed plain object without recursing.

class Plain; end
x = [Plain.new, 1][0]
p x == 1, x == x
class Object
  def ==(o) = o == 2
end
p x == 2, x == x
class Object
  remove_method :==
end
p x == 3, x == x
