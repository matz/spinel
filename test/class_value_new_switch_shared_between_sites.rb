# Two `new` calls on a Class value only the run knows build the same
# objects through one switch over the program's classes, whichever site
# runs it; a call passing a block keeps its own.
class Headers
  def initialize(h = {}) = @h = h
  def size = Integer === @h ? @h : @h.size   # (not Integer#size: the word size)
end

class Plain
  def size = 0
end

class Counted
  @@made = 0
  def initialize
    @@made += 1
    @n = @@made
  end
  def size = @n
end

class Response
  def initialize(status = 200)
    @status = status
    @headers = Headers.new
    yield self if block_given?
  end
  attr_reader :status, :headers
  def size = @status
end

class Pair
  def initialize(a, b = :none)
    @a = a
    @b = b
  end
  def size = [@a, @b].inspect
end

class Factory
  def initialize(k) = @k = k
  def make = @k.new
  def make_again = @k.new
  def make_with(x) = @k.new(x)
  def make_with_again(x) = @k.new(x)
  def make_tapped(&blk) = @k.new(&blk)
end

[Headers, Plain, Counted, Response].each do |k|
  f = Factory.new(k)
  a = f.make
  b = f.make_again
  puts "#{a.class} #{b.class} #{a.size} #{b.size}"
end

[Pair, Response, Headers].each do |k|
  f = Factory.new(k)
  puts "#{f.make_with(1).size} #{f.make_with_again(2).size}"
end

tf = Factory.new(Response)
r = tf.make_tapped { |x| puts "tapped #{x.status}" }
puts r.headers.size
