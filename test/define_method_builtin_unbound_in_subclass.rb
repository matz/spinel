class List < Array
  define_method(:count_all, Array.instance_method(:length))
end
class Table < Hash
  define_method("keys_of", Hash.instance_method(:keys))
end
class Base < String; end
class Text < Base
  define_method(:n, String.instance_method(:size))
end
class Short < Text
  def size = 99
end
l = List.new
l << 1 << 2
p l.count_all
t = Table.new
t[:a] = 1
p t.keys_of
p Text.new("hello").n
p Short.new("ab").n
class Up < String
  define_method(:loud, String.instance_method(:upcase))
end
class Quiet < Up
  def upcase = "shh"
end
p Quiet.new("hey").loud
p Quiet.new("hey").upcase
class Deep < Array
  define_method("long_xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx", Array.instance_method(:length))
  public
  define_method(:pub_len, Array.instance_method(:length))
end
d = Deep.new
d << 7
p d.send(:long_xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx)
p d.pub_len
