class C
  define_method(:pipe, Kernel.instance_method(:then))
  define_method(:pipe2, Object.instance_method(:yield_self))
  define_method(:peek, Object.instance_method(:tap))
  define_method(:call_it, Kernel.instance_method(:send))
  define_method(:call_pub, Kernel.instance_method(:public_send))
  define_method(:sort_of?, Kernel.instance_method(:kind_of?))
  define_method(:absent?, Kernel.instance_method(:nil?))
  define_method(:copy, Kernel.instance_method(:dup))
  define_method(:twin, Object.instance_method(:clone))
  define_method(:lock, Kernel.instance_method(:freeze))
  define_method(:number, Kernel.instance_method(:hash))

  attr_accessor :v

  def twice(x) = x * 2
  def each_two = yield(1, 2)

  private

  def secret = :secret
end

o = C.new
o.v = 5
p o.pipe { |x| x.v + 1 }
p o.pipe.class, o.pipe.first.v
p o.pipe2 { 8 }
p o.peek { |x| x.v = 6 }.v
begin
  o.peek
rescue LocalJumpError => e
  p e.message
end
n = 0
p o.pipe { n += 1; next :next }, o.peek { break :broke }, n
def early(o) = (o.peek { return :early }; :late)
p early(o)
p o.call_it(:twice, 21), o.call_it(:secret), o.call_pub(:twice, 4)
p o.call_it(:each_two) { |a, b| a + b }
begin
  o.call_pub(:secret)
rescue NoMethodError => e
  p e.message[0, 29]
end
begin
  o.pipe(1)
rescue ArgumentError => e
  p e.message
end
p o.sort_of?(C), o.sort_of?(Comparable), o.absent?
p o.copy.v, o.twin.equal?(o), o.number == o.hash
p o.lock.frozen?, o.copy.frozen?, o.twin.frozen?

module Piped
  define_method(:pipe_in, Kernel.instance_method(:then))
end
class List < Array
  include Piped
  define_method(:peek, Kernel.instance_method(:tap))
end
l = List.new
l << 3
p l.pipe_in { |x| x.sum }, l.peek { |x| x << 4 }

Pair = Struct.new(:a, :b) do
  define_method(:pipe, Kernel.instance_method(:then))
  define_method(:copy, Kernel.instance_method(:dup))
  define_method(:same, Kernel.instance_method(:itself))
end
s = Pair.new(1, 2)
p s.pipe { |x| x.a + x.b }, s.copy, s.copy.equal?(s), s.same.equal?(s)

class Order
  define_method(:twin, Kernel.instance_method(:clone))
  define_method(:seal, Kernel.instance_method(:freeze))
end
p Order.new.seal.frozen?, Order.new.twin.frozen?
