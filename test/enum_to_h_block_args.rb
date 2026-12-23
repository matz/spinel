# Enumerator#to_h with a block hands it each step's values as the step
# yielded them: `|a|` takes the first of several, `|*r|` all of them, none
# for an empty step. A typed Enumerator packed them into one Array for a
# lone parameter, and one read out of a container for a rest too.
def box(x) = [x, 1].first
two = Enumerator.new { |y| y.yield(:a, 1); y.yield(:b, 2) }
three = Enumerator.new { |y| y.yield(1, 2, 3) }
one = Enumerator.new { |y| y << 5; y << [6, 7] }
none = Enumerator.new { |y| y.yield }
wide = Enumerator.new { |y| y.yield(*(1..20)) }

p two.to_h { |*r| [r, 1] }
p two.to_h { |a| [a, 1] }
p two.to_h { |a, b| [b, a] }
p two.to_h { |a, *b| [a, b] }
p three.to_h { |a| [a, 1] }
p one.to_h { |a| [a, 1] }
p one.to_h { |*r| [r, 1] }
p none.to_h { |*r| [r, 1] }
p [4, 5].each_with_index.to_h { |a| [a, 1] }
p [4, 5].each_with_index.to_h { |*r| [r, 1] }
p({ k: 1 }.each.to_h { |*r| [r, 1] })

[two, three, one, none, wide, { k: 1 }.each, [4, 5].each_with_index, [8].each,
 [[1, 2]].each, [3].each_with_object(:m), (1..4).each_slice(2), { k: 1 }.each_with_index].each do |e|
  p box(e).to_h { |*r| [r, 1] }
  p box(e).to_h { |a| [a, 1] }
  p box(e).to_h { |a, b| [[a, b], 1] }
  p box(e).to_h { |a, *b| [[a, b], 1] }
end
# a step of more values than a Fiber's stack would hold
vast = Enumerator.new { |y| y.yield(*(1..200_000)) }
p box(vast).to_h { |*r| [r.size, r.last] }, box(vast).to_h { |a, b| [a, b] }
# a Hash the step yields last stays a value, not the block's keywords
tagged = Enumerator.new { |y| y.yield(:key, { tag: 7 }) }
p box(tagged).to_h { |x, tag: 0| [x, tag] }, box(tagged).to_h { |*r, tag: 0| [r, tag] }, tagged.to_h { |x, tag: 0| [x, tag] }
