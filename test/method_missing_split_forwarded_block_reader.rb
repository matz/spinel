# A reader that leaves a block unused (last, first, take), called with a
# forwarded &b on a receiver that may be an Array or an object whose class
# has a method_missing: the split sends the object to method_missing with
# the block, and the Array's call is the reader's, the block left unused.
# The Array's call raised NoMethodError, answered nil, or did not build
# beside a method_missing that answers a typed Array.
class Hook
  def method_missing(n, *a, &b) = b ? [:blk, n] : [:mm, n, a]
end

def lst(o, &b) = o.last(&b)
def lstk(o, k, &b) = o.last(k, &b)
def lsts(o, *a, &b) = o.last(*a, &b)
def tk(o, *a, &b) = o.take(*a, &b)

p lst([3, 1]), lst(Hook.new), lst(Hook.new) { 1 }
p lstk([3, 1, 2], 2), lstk(Hook.new, 2), lstk(Hook.new, 2) { 1 }
p lsts([3, 1], 1), lsts([3, 1]), lsts(Hook.new, 1), lsts(Hook.new, 1) { 2 }
p tk([5, 6, 7], 2), tk(Hook.new, 2), tk(Hook.new, 2) { 3 }
