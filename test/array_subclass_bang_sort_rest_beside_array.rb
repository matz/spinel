# An Array subclass defines map!, collect!, sort and sort! taking `*a`
# and a block, and a method is handed both its instances and a plain
# Array (and a subclass without its own methods): the subclass runs its
# own method, the others the builtin with the block.

class Own < Array
  def map!(*a, &blk) = [:own, :map!, a.size, blk.call(1)]
  def collect!(*a, &blk) = [:own, :collect!, a.size]
  def sort(*a, &blk) = block_given? ? [:own_b, :sort, blk.call(1, 2)] : [:own, :sort]
  def sort!(*a, &blk) = block_given? ? [:own_b, :sort!] : [:own, :sort!]
end

class Plain < Array
end

def m(v) = v.map! { |x| x * 2 }
def c(v) = v.collect! { |x| x + 1 }
def s(v) = v.sort { |a, b| b <=> a }
def sb(v) = v.sort! { |a, b| b <=> a }

[[3, 1, 2], Own.new([3, 1, 2]), Plain.new([3, 1, 2])].each do |v|
  p m(v.dup)
  p c(v.dup)
  p s(v.dup)
  p sb(v.dup)
end
x = Plain.new([5, 4])
m(x)
p x
p x.class
y = Own.new([5, 4])
sb(y)
p y
p s(%w[b c a])
p m([1.5, 2])
p((m([1].freeze) rescue $!.class))
