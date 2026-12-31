# method_defined? of a name only the run knows, on a program class below a
# builtin one: the builtin's methods answer, but for those the class undefines.
class MyHash < Hash
  def own = 1
end
class Narrow < Hash
  undef_method :[]=
end
class Below < Narrow; end
class MyArray < Array; end
class MyString < String; end
class Failure < StandardError; end
class Plain; end
Point = Struct.new(:x)
Pair = Data.define(:a)
def ask(c, n) = [c.method_defined?(n), c.method_defined?(n, false), c.public_method_defined?(n), c.private_method_defined?(n)]
CLASSES = [MyHash, Narrow, Below, MyArray, MyString, Failure, Plain, Point, Pair, Hash, String]
%w[[]= << own fetch message to_a x to_h upcase to_s puts nope].each do |n|
  CLASSES.each { |c| puts "#{c}##{n} #{ask(c, n).inspect}" }
end
CLASSES.each { |c| puts "#{c} #{c.method_defined?(:[]=)}" }

# a nearer builtin ancestor's method decides ahead of a farther reopened one
class IndexError
  private def key = 1
end
class Lookup < KeyError; end
p Lookup.method_defined?(["key"].first)
p Lookup.private_method_defined?(["key"].first)
