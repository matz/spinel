# The keywords of Array#delete and Hash#delete are their Hash argument, which
# a `&` operand's block is given where it is not found.
def del(x, h, b) = x.delete(**h, &b)
blk = ->(v) { [:none, v] }
h = { k: 1 }
x = [1, 2]
p x.delete(**h, &blk), x.delete(k: 1, &blk), x.delete(k: 1, **h, &blk), x
p del([1], h, blk), del([1], h, nil), del(["a"], h, blk), del([1.5], h, blk), del([:a, nil], h, blk)
p del([1, { k: 1 }], h, blk), del([{ k: 1 }], h, nil)
p({ 1 => 2 }.delete(**h, &blk), { { k: 1 } => 3 }.delete(**h, &blk), { a: 1 }.delete(**h, &blk))
ints = { 1 => 2 }
p del(ints, h, blk), del(ints, h, nil), ints
p ints.delete(1, &blk), ints
begin
  del(ints.freeze, h, blk)
rescue FrozenError => e
  puts e.message
end
