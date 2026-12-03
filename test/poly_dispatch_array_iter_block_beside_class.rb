# A method handed both a plain Array and an object whose class (no Array)
# defines one of Array's block iterators that the poly surface does not
# drive as a proc: the object runs its own method with the block, the
# Array the builtin with the same block, and the call answers either value.

class Box
  def initialize(v) = @v = v
  def rindex(&blk) = [:box_rindex, blk.call(@v)]
  def uniq!(&blk) = [:box_uniq!, blk.call(@v)]
  def zip(*a, &blk) = [:box_zip, a.size, blk.call(@v)]
  def bsearch(&blk) = [:box_bsearch, blk.call(@v)]
  def bsearch_index(&blk) = :box_bsearch_index
  def chunk_while(&blk) = [:box_chunk_while, blk.call(@v, @v)]
  def slice_when(&blk) = [:box_slice_when, blk.call(@v, @v + 1)]
  def chunk(&blk) = [:box_chunk, blk.call(@v)]
  def fill(*a, &blk) = [:box_fill, a, blk.call(@v)]
  def product(*a, &blk) = :box_product
  def combination(n, &blk) = [:box_combination, n]
  def each_with_object(memo, &blk) = [:box_ewo, memo]
  def first(*a, &blk) = [:box_first, a]
  def take(n, &blk) = [:box_take, n]
  def count(*a, &blk) = [:box_count, a]
  def inspect = "#<Box #{@v}>"
end

def ri(v) = v.rindex { |x| x == 3 }
def un(v) = v.uniq! { |x| x % 2 }
def zp(v) = v.zip([7, 8]) { |x| x }
def bs(v) = v.bsearch { |x| x >= 2 }
def bi(v) = v.bsearch_index { |x| x >= 2 }
def cw(v) = v.chunk_while { |a, b| b == a + 1 }
def sw(v) = v.slice_when { |a, b| b < a }
def ch(v) = v.chunk { |x| x.odd? }
def fl(v) = v.fill { |i| i * 10 }
def pr(v) = v.product([0]) { |t| t }
def cb(v) = v.combination(2) { |t| t }
def ew(v) = v.each_with_object([]) { |x, acc| acc << x * 2 }
def fs(v) = v.first(2) { |x| x }
def tk(v) = v.take(1) { |x| x }
def ct(v) = v.count(3) { |x| x }
def dropped(v)
  v.uniq! { |x| x % 3 }
  v
end

def show(r) = r.is_a?(Enumerator) ? r.to_a : r

p ri([3, 1, 3, 2]), ri(Box.new(3))
a = [1, 3, 2, 4]
p un(a), a, un([1, 3]), un(Box.new(5))
p zp([1, 2]), zp(Box.new(1))
p bs([1, 2, 3]), bs(Box.new(2))
p bi([1, 2, 3]), bi(Box.new(2))
p show(cw([1, 2, 4, 5, 7])), cw(Box.new(1))
p show(sw([1, 2, 1, 3])), sw(Box.new(1))
p show(ch([1, 3, 2, 5])), ch(Box.new(4))
p fl([1, 2, 3]), fl(Box.new(2))
p pr([1, 2]), pr(Box.new(0))
p cb([1, 2, 3]), cb(Box.new(0))
p ew([1, 2]), ew(Box.new(0))
p fs([4, 5, 6]), fs(Box.new(0))
p tk([4, 5]), tk(Box.new(0))
p ct([3, 1, 3]), ct(Box.new(0))
p dropped([1, 4, 2, 5]), dropped(Box.new(9))
p((ri([1].freeze)))
p((un([1, 1].freeze) rescue $!.class))
