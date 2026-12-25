# A top-level class_eval block that runs statements beside its defs, one
# of them reading a constant the runtime defines (ARGV), on a builtin
# class and on the program's; and the block's value where its last
# statement is a def that other statements come ahead of.
String.class_eval do
  ARGV.each { bar3 }
  def bar2 = :b2
end
class Foo
end
Foo.class_eval do
  $seen = ARGV.size
  def foo1 = :f1
end
x = String.class_eval do
  ARGV.each { bar2 }
  def bar3 = :b3
end
y = Foo.class_eval do
  $g = 1
  attr_accessor :q
  def foo2 = :f2
end
p "h".bar2, "h".bar3, x
f = Foo.new
f.q = 2
p f.foo1, f.foo2, f.q, y, $seen, $g
