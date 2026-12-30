# A class's own `!=` that takes and calls a block still receives the block
# when the receiver is a class value known only at run time.
class NeBlock
  def self.!=(other, &blk)
    [:ne_block, blk.call(other)]
  end
end

class NeSibling
  def self.!=(other)
    [:ne_sibling, other]
  end
end

x = NeBlock
p x.!=(:value) { |v| [:x_block, v] }
y = ARGV.empty? ? NeBlock : NeSibling
p y.!=(:answer) { |v| [:y_block, v] }

def call_ne(k, v)
  k.!=(v) { |got| [:arg_block, got] }
end

p call_ne(NeBlock, :arg)
p call_ne(NeSibling, :arg)
