# A `...` handed to a literal send, which an Enumerator over the forwarder runs with a block.
class W
  def initialize(a) = @a = a
  def map!(...) = @a.__send__(:map!, ...)
  def select!(...) = @a.public_send(:select!, ...)
end
w = W.new([1, 2, 3])
p w.enum_for(:map!).with_index { |x, i| x * i }
w.to_enum(:select!).each { |x| x > 0 }
p w.map! { |x| x + 1 }
