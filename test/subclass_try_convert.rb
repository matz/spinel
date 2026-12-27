# try_convert on a class below String, Array or Hash is the builtin's: the
# value itself or its conversion, no object of the subclass made.
class Text < String; end
class Deep < Text; end
class List < Array; end
class Map < Hash; end
class Conv
  def to_str = "conv"
  def to_ary = [7]
  def to_hash = { z: 1 }
end
class Plain; end

p Text.try_convert("x"), Text.try_convert(3), Text.try_convert(nil), Deep.try_convert(Conv.new)
p List.try_convert([1]), List.try_convert("s"), List.try_convert(Conv.new)
p Map.try_convert({ a: 1 }), Map.try_convert([1]), Map.try_convert(Conv.new)
p Text.try_convert(Text.new("t")).class, Deep.try_convert("t").class
p Text.send(:try_convert, "sent"), Deep.public_send(:try_convert, 1)
begin
  Text.try_convert
rescue ArgumentError => e
  puts e.message
end

# the class held in a parameter, an instance variable or a list
def conv(k, x) = k.try_convert(x)
[Text, Deep, List, Map, String, Array, Hash].each do |k|
  p [k, ["s", [1], { a: 1 }, nil, 3, :sym, Conv.new].map { |x| conv(k, x) }]
end
class Holder
  def initialize(k) = @k = k
  def go(x) = @k.try_convert(x)
end
p Holder.new(Text).go("i"), Holder.new(List).go("i")
p [Text, List].map { |k| k.try_convert("m") }
begin
  conv(Plain, 1)
rescue NoMethodError => e
  puts e.message
end

# only a subclass is ever a value
def only(k) = k.try_convert({ b: 2 })
p only(Map)

# a guard
def guarded(k, x) = k.respond_to?(:new) ? k.try_convert(x) : :none
p guarded(Text, "g")
