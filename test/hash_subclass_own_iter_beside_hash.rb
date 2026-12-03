# A Hash subclass defines map and each itself, and a method is handed its
# instance, a plain Hash and an Array: the subclass runs its own method,
# the others their builtin walk with the block.

class H < Hash
  def map(&blk) = [:h_map, blk.call(1, 2)]
  def each(&blk) = [:h_each]
end
def m(v) = v.map { |k, x| [k, x] }
def e(v) = v.each { |k, x| x }
h = H.new
h[:a] = 1
p m(h), m({b: 2}), m([5])
p e(h), e({b: 2}), e([5])
