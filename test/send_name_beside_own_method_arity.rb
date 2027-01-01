# ...and beside a method of a class that takes another count.
class K
  def select(x) = "own #{x}"
end
def args(o, n, *a, &b) = o.public_send(n, *a, &b)
def blk(o, n, &b) = o.public_send(n, &b)
p args(K.new, :select, 1)
p blk([1, 2], :select) { |x| x > 1 }
begin
  blk(K.new, :select) { 1 }
rescue ArgumentError => e
  puts e.message
end
