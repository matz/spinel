# An Array subclass defines Array's block iterators itself (no super), and
# a method is handed its instances, a subclass that leaves them to Array,
# and a plain Array: the subclass runs its own method, whether the poly
# surface drives the name as a proc (map, select, each, each_index) or the
# dispatch's default re-enters the builtin (rindex, zip, chunk_while), and
# the others run Array's with the block.

class Own < Array
  def map(*a, &blk) = [:own_map, blk.call(1)]
  def select(*a, &blk) = [:own_select, a.size]
  def each(*a, &blk) = [:own_each, blk.call(2)]
  def each_index(&blk) = [:own_each_index]
  def sort_by(&blk) = [:own_sort_by, blk.call(3)]
  def rindex(*a, &blk) = [:own_rindex, blk.call(4)]
  def zip(*a, &blk) = [:own_zip, a.size]
  def chunk_while(&blk) = [:own_chunk_while, blk.call(1, 2)]
  def uniq!(&blk) = [:own_uniq!]
end

class Plain < Array
end

def m(v) = v.map { |x| x * 2 }
def s(v) = v.select { |x| x.odd? }
def e(v) = v.each { |x| x }
def ei(v) = v.each_index { |i| i }
def sb(v) = v.sort_by { |x| -x }
def ri(v) = v.rindex { |x| x == 3 }
def zp(v) = v.zip([7]) { |t| t }
def cw(v) = v.chunk_while { |a, b| b == a + 1 }
def un(v) = v.uniq! { |x| x % 2 }

[Own.new([3, 1, 2, 3]), Plain.new([3, 1, 2, 3]), [3, 1, 2, 3]].each do |a|
  p m(a), s(a), e(a), ei(a), sb(a), ri(a), zp(a)
  r = cw(a)
  p r.is_a?(Enumerator) ? r.to_a : r
  p un(a.dup)
  p a, a.class
end
