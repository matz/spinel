# In a class over Array, the block handed to chunk_while, slice_when or chunk
# on self may read the method's own block, and find_all without a block
# through super is the Array's.
class L < Array
  def bare(&b) = chunk_while(&b)
  def own(&b) = self.slice_when(&b)
  def runs(&b) = b ? chunk(&b) : nil
  def wrapped(&b)
    r = chunk_while { |x, y| b.call(x, y) }
    r
  end
  def find_all(&b) = b ? super(&b) : super()
end
l = L.new([3, 1, 2, 2])
same = proc { |a, b| a == b }
odd = proc { |a| a.odd? }
p l.bare(&same).to_a
p l.own(&same).to_a
p l.runs(&odd).to_a
p l.runs
p l.wrapped(&same).to_a
p l.bare { |a, b| a > b }.to_a
p l.find_all { |a| a < 3 }
p l.find_all.to_a
