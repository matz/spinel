pair = ->(a = 1, (x, y)) { [a, x, y] }
p pair.call([3, 4])
p pair.call(2, [3, 4])
p pair.parameters
p ->((a, b), *r, (c, d)) { [a, b, r, c, d] }.call([1, 2], 3, [4, 5])
p ->(*r, (x, *y, z)) { [r, x, y, z] }.call(0, [1, 2, 3, 4])
p ->(a = 1, (x, y)) {}.call([2, 3])
p proc { |a = 1, (x, y)| [a, x, y] }.call([3, 4])
p [[1, [2, 3]]].map { |a = 1, (x, y)| [a, x, y] }

def unpack(a = 1, (b, c))
  [a, b, c]
end
p unpack([2, 3])

f = ->(*r, (x, y), before: x, read: -> { x }) { [r, x, y, before, read.call] }
p f.call(1, [2, 3])

class PostPair
  def to_ary
    puts :converted
    [4, 5]
  end
end
p ->(*r, (x, y)) { [r, x, y] }.call(1, PostPair.new)
p ->(*r, (*)) { r }.call(1, PostPair.new)

def empty_post(*r, (x, y))
end
p empty_post([5, 6])
p [[1, 2]].map { |(*)| }
p [[1, 2]].map { |*r, (a, b)| }
