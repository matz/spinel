# `new` on the Enumerator class read out of a container or through a
# parameter: the block is the generator, handed a yielder, as
# `Enumerator.new { |y| ... }` builds it.
def id(v) = v

def err
  yield
rescue => e
  p [e.class, e.message]
end

e = [Enumerator, 1][0].new { |y| y << 1 << 2; y.yield 3; y.to_proc.call(4) }
p e.class
p e.to_a
p e.next
p e.first(2)
p e.map { |x| x * 10 }

f = id(Enumerator).new(3) { |y| 3.times { |i| y.yield i, i * i } }
p f.size
p f.to_a

g = [Enumerator, 1][0].new do |y|
  n = 0
  loop { y << n; n += 1 }
end
p g.take(4)
p g.lazy.map { |x| x * 2 }.first(3)

ext = [Enumerator, 1][0].new { |y| y.yield; y.yield(:a); :done }
p ext.next, ext.next
p((ext.next rescue :stop))

err { [Enumerator, 1][0].new }
err { [Enumerator, 1][0].new(1, 2) { } }

# a block on a value that cannot be Enumerator keeps its own reading
p [Array, 1][0].new(3) { |i| i * 2 }
h = [Hash, 1][0].new { |hh, k| hh[k] = k.to_s * 2 }
p h[:ab]
