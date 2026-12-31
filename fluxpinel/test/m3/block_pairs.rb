# one Array for a block with two parameters or more
p({ a: 1, b: 2 }.each { |k, v| p [k, v] })
p [[1, 2, 3], [4], [], [nil, 5], 6, nil, [[7, 8], 9]].map { |x, y| [x, y] }
p [[1, 2, 3], [4, 5]].map { |x, y, z| [x, y, z] }
p [[1, 2]].each_with_index.map { |x, i| [x, i] }
p [[1, 2]].map(&->((a, b)) { a + b })
class Pair < Array; end
class Conv
  def to_ary = [:from, :to_ary]
end
p [Pair.new([1, 2]), Conv.new].map { |x, y| [x, y] }
def y1 = yield([1, 2])
def y2 = yield([1, 2], 3)
p y1 { |a, b| [a, b] }, y2 { |a, b| [a, b] }, y1 { |a, | a }, y1 { |a| a }
# the block changes the Array it came from
rows = [[1, 2], [3, 4]]
rows.each { |a, b| rows[0].clear; GC.start; p [a, b] }
keep = []
{ x: 1, y: 2 }.each { |k, v| keep << -> { [k, v] } }
p keep.map(&:call)
p({ a: 3, b: 1 }.sort_by { |_, v| v }, { a: 3 }.map { |k, v| [k, v + 1] }, { a: 1 }.any? { |k, v| v == 1 })
proc = proc { |a, b| [a, b] }
p proc.call([1, 2]), proc.call(1), proc.call([1]), proc.yield([5, 6, 7])
p [Array.new(4096, 7)].map { |a, b| [a, b] }
p [[1, 2, 3, 4]].map { |a, b, *rest| [a, b, rest] }
