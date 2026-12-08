# `new` with a block on a Class value that may be Hash or Array, beside a
# class whose initialize yields or passes its block to super: the builtin
# takes the block (a Hash's default proc, an Array's element values).

class Sub < Hash
  def initialize(&blk)
    super(&blk)
  end
end

class Y
  attr_reader :v
  def initialize
    @v = yield 2
  end
end

x = [Hash, Sub].first.new { |h, k| h[k] = k.to_s * 3 }
p x[:ab], x.class
s = [Sub, Hash].first.new { |h, k| h[k] = k.to_s * 2 }
p s[:cd], s.class

h = [Hash, Y].first.new { |hh, k| "d#{k}" }
p h[:z], h.size
p [Y, Hash].first.new { |n| n * 10 }.v

a = [Array, Y].first.new(3) { |i| i * i }
p a

