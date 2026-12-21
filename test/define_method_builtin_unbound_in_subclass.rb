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
# a non-public section (a block's word, self.private) is not made public by the rewrite
class SecA < String
  [1].each { private }
  define_method(:n, String.instance_method(:size))
end
class SecB < String
  self.private
  define_method(:n, String.instance_method(:size))
end
p SecA.public_method_defined?(:n)
p SecB.public_method_defined?(:n)
# a method the builtin keeps private is not aliased (the alias would be private, define_method's is public)
class Init < String
  define_method(:re_init, String.instance_method(:initialize))
end
p Init.private_method_defined?(:re_init)
# a public method of the builtin whose name Kernel keeps private (select) is still aliased; method_missing is not
class A < Array
  define_method(:pick, Array.instance_method(:select))
end
p A.new([1, 2, 3]).pick(&:odd?)
class H < Hash
  define_method(:pick, Hash.instance_method(:select))
end
h = H.new
h[:a] = 1
h[:b] = 2
p h.pick { |k, v| v > 1 }
class Mm < String
  define_method(:mm, String.instance_method(:method_missing))
end
p Mm.private_method_defined?(:mm)
