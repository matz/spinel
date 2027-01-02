# with_index counts for itself over a walk of an Array subclass, an Array and
# a Hash: a program's own Integer#+ does not change the indexes.
class Integer
  def +(n) = 100
end

class L < Array; end

p L.new([3, 4, 5]).map.with_index { |x, i| i }
p L.new([3, 4, 5]).select.with_index(1) { |x, i| i == 3 }
p [3, 4, 5].group_by.with_index { |x, i| i }.keys
p({ a: 1, b: 2, c: 3 }.map.with_index { |(k, v), i| [k, i] })
