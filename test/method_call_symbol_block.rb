def two(a, b, &block) = block.call(a, b)
def one(a, &block) = block.call(a)
def part(s, long) = long ? yield(s, 1, 2) : yield(s, 1)

p method(:two).call(12, 8, &:gcd)
p method(:one).call(12, &:succ)
slice = method(:part)
p slice.call("abcd", false, &:slice)
p slice.call("abcd", true, &:slice)
p method(:two).call(12, 8, &:+)

class Item
  def extra(*args) = args
end

def many(i) = yield(i, 1, 2, 3, 4, 5)
p method(:many).call(Item.new, &:extra)
