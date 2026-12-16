# x[i] += v, ||= and &&= on an object whose class answers [] and []=
# through method_missing (a delegator): the read and the store are the two
# calls, as `x[i] = x[i] + v` makes them.
require "delegate"

class W
  def initialize(a) = @a = a
  def method_missing(m, *args) = @a.__send__(m, *args)
  def respond_to_missing?(m, p = false) = @a.respond_to?(m, p)
end
w = W.new([1, 2])
w[0] += 2
p w[0]
w[1] *= 5
p w[1]

h = W.new({ a: 1 })
h[:a] += 10
h[:b] ||= 7
h[:a] &&= h[:a] + 1
p h[:a], h[:b]

class Holder
  def initialize = @d = SimpleDelegator.new([1, 2])
  def bump
    @d[0] += 2
    @d[0]
  end
end
p Holder.new.bump

d = SimpleDelegator.new([10, 20])
d[1] -= 5
p d[1]

class Logged
  def initialize = @h = {}
  def [](k)
    puts "get #{k}"
    @h[k] || 0
  end
  def method_missing(m, *args)
    puts "mm #{m}"
    @h.__send__(m, *args)
  end
  def respond_to_missing?(m, p = false) = true
end
l = Logged.new
l[:x] += 3
p l[:x]
