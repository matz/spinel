# each with a block on a blockless flat_map Enumerator held in a boxed
# slot splices what a program object's #to_ary answers, as flat_map with
# the block does: an Array is spliced, nil keeps the object as one
# element, and any other answer is CRuby's TypeError.
class Pair
  def initialize(a, b) = (@a = a; @b = b)
  def to_ary = [@a, @b]
end

class Hidden
  def initialize(v) = @v = v
  def inspect = "#<Hidden #{@v}>"

  private

  def to_ary = [@v, @v]
end

class NoArray
  def inspect = "#<NoArray>"
  def to_ary = nil
end

class Bad
  def to_ary = 1
end

e = [1, 2].flat_map
e = :sym if ARGV.size > 99
p e.each { |x| Pair.new(x, -x) }
h = [3].flat_map
h = :sym if ARGV.size > 99
p h.each { |x| Hidden.new(x) }
n = [4].flat_map
n = :sym if ARGV.size > 99
p n.each { |x| [NoArray.new, x] }
p n.each { |x| NoArray.new }
p [1, 2].flat_map { |x| Pair.new(x, x) }
b = [5].flat_map
b = :sym if ARGV.size > 99
begin
  b.each { |x| Bad.new }
rescue TypeError => ex
  p ex.message
end
