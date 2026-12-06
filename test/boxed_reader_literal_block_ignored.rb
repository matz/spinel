# A block written at a call of a reader that leaves it unused, on a boxed
# receiver: the call answers as the blockless one, the block never run.
def head(o) = o.first { raise "ran" }
p head([1, 2])
def head_n(o, n) = o.first(n) { raise "ran" }
p head_n([1, 2], 1)
begin
  head("s")
rescue NoMethodError => e
  puts e.message
end
class Object
  def try_blk(*args) = public_send(*args) { }
end
p 65.try_blk(:to_r)
p "s".try_blk(:chars)
p 1.try_blk(:to_s)
p 5.try_blk(:to_s, 2)
p 65.try_blk(:digits)
p "s".try_blk(:inspect)
p [4, 5].try_blk(:first)
p 1.try_blk(:succ)
begin
  1.try_blk(:nope)
rescue NoMethodError => e
  puts e.message
end
