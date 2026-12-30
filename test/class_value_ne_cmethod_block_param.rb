# A dynamic class value's blockless `!=` call still passes the absent block
# to a class `!=` that declares &blk, beside one that takes no block.
class TakesBlock
  def self.!=(other, &blk)
    blk.nil? && other.nil?
  end
end

class TakesOtherBlock
  def self.!=(other, &blk)
    blk.nil?
  end
end

class PlainNe
  def self.!=(other)
    other == :plain
  end
end

class Plain; end

k = ARGV.empty? ? TakesBlock : PlainNe
p k.!=(nil)
p k.!=(:plain)
p k.!=(nil)

def ne_no_block(k, v)
  k.!=(v)
end

p ne_no_block(TakesBlock, nil)
p ne_no_block(TakesOtherBlock, nil)
p ne_no_block(PlainNe, :plain)
p ne_no_block(PlainNe, nil)
p ne_no_block(Plain, nil)
