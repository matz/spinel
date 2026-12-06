# A receiverless recursive call, with no block, of a method an Array
# reopening adds that takes &block and hands it on.
class Array
  def f(v = nil, &block)
    index(&block)
    f if ARGV.size > 99
  end

  def g(&block)
    index(&block)
    g if ARGV.size > 99
  end

  def depth_index(n = 0, &block)
    return [n, block_given?, index(&block)] if n >= 2
    depth_index(n + 1)
  end
end

p [].f
p [1, 2].f { |x| x == 2 }
p [3].g
p [4, 5].depth_index
p [4, 5].depth_index { |x| x == 5 }
