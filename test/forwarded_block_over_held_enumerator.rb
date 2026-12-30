# A method's own block handed on to a walk of an Enumerator held in a variable takes every value a step yields, as one
# written on the walk does not: a lone |x| takes the first of two. Without a block the walk answers an Enumerator over
# the one it is called on.
def held(e, &b) = e.map(&b)
def sent(n, &b) = [1, 2, 3].each_with_index.send(n, &b)
def shown(r) = p(r.is_a?(Enumerator) ? [r.inspect, r.to_a] : r)

shown held([1, 2, 3].each_with_index) { |x| x }
shown held([1, 2, 3].each_with_index) { |x, y| y }
shown held([1, 2, 3].each_with_index) { |*r| r }
shown held([1, 2, 3].each_with_index, &:+)
shown held([1, 2, 3].each_slice(2)) { |x| x }
shown held([1, 2, 3].each_slice(2)) { |x, y| y }
shown held([1, 2, 3].each_slice(2))
shown sent(:map) { |x| x }
shown sent(:map) { |x, y| [y, x] }
shown sent(:select) { |x, y| y > 0 }

slices = [3, 1, 2].each_slice(2)
[proc { |x| x }, nil].each do |t|
  shown slices.map(&t)
  shown slices.each(&t)
end
