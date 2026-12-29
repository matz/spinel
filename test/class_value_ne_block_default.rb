# A block-carrying `!=` on a class value when no class defines its own `!=`
# keeps the Boolean default (identity, or the negated own `==`) and ignores
# the block.
class EqOnly
  def self.==(other)
    other == :same
  end
end

class Plain; end

x = EqOnly
p x.!=(:same) { |v| v }
p x.!=(Plain) { |v| v }

def ne_block(k, v)
  k.!=(v) { |got| [:block, got] }
end

p ne_block(EqOnly, :same)
p ne_block(EqOnly, :other)
p ne_block(Plain, Plain)
p ne_block(Plain, :other)

[EqOnly, Plain].each do |k|
  p k.!=(:same) { |v| [:from_block, v] }
  p k.!=(k) { |v| [:from_block, v] }
end
