# A push that does not fit onto a local a memo method answered (`@k ||= [..]`)
# goes into the memo's Array, not a converted copy, also where the local may
# be nil or a Hash's keys.
class Bag
  def keys = @k ||= ["x"]
  def k = @k
end
class Box
  def items
    @items ||= []
  end
end
def run(o)
  k = o.keys
  k = nil if ARGV.size > 99
  k << 5
end
a = Bag.new
run(a)
p run({ 1 => 2 })
p a.k
b = Bag.new
k = b.keys
k << :s
p b.k, b.keys.size
x = Box.new
i = x.items
i << 1
i << "two"
p x.items
