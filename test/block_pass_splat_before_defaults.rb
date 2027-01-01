# The splat converts in place. A plain keyword and a block read let
# the following positional mutate the Array before it is expanded.
$n = 0
def gather(*args, key: 0, x: ($n += 1), y: ($n += 1), &block)
  p args
end
@callback = proc {}
a = [1, 2]
gather(*a, a.pop, key: 5, &@callback)

class Items
  def to_a
    puts :convert
    $items
  end
end
def last
  puts :pop
  $items.pop
end
$items = [1, 2]
gather(*Items.new, last, key: 5, &@callback)
# A computed keyword or a second splat requires the earlier copy.
a = [1, 2, 3]
gather(*a, a.pop, key: a.pop, &@callback)
a = [1, 2]
gather(*a, a.pop, *a, key: 5, &@callback)

# The default must see the expanded arguments, and its assignment
# must not replace the block already passed to the call.
def bind(*args, key: 0, x: $change.call, &blk)
  p args, blk.call, __callee__
end
alias again bind
blk = proc { :old }
a = [1, 2]
$change = proc { a.clear; blk = proc { :new }; 0 }
again(*a, a.pop, key: 5, &blk)
p a, blk.call
