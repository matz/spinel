# A yield in the body of a class or a module is a SyntaxError in an eval too
["class Foo; yield; end", "module Foo2; yield 1; end", "class Foo; [1].each { yield }; end",
 "class << self; yield; end", "class Foo; def a; yield; end; end; :ok",
 "class Foo; def a; class << self; yield; end; end; end", "class Foo; -> { yield }; end",
 "class Foo\n  define_method(:x) { yield }\nend", "class Foo; defined?(yield); end; :fine"].each do |s|
  p eval(s, binding, "e.rb", 3)
rescue SyntaxError => e
  p e.message, e.backtrace, e.backtrace_locations
end
def m = eval("yield 3")
p m { |x| x + 1 }
p defined?(Foo2)

# the superclass, the path and the object of a class are outside of it
def super_of = eval("class Sub1 < yield; end; Sub1.superclass")
p super_of { StandardError }
def open_of = eval("class << yield; def zq = 1; end")
object = Object.new
open_of { object }
p object.zq
def class_in = eval("class (yield)::InClass; end")
def module_in = eval("module (yield)::InModule; end")
class_in { Comparable }
module_in { Comparable }
p Comparable::InClass, Comparable::InModule
# a branch that the compiler leaves out
p eval("class Dead1; yield if false; end"), eval("class Dead2; if false; yield; else; 6; end; end")
p eval("class Dead3; yield unless true; end")
["class Live1; if true; yield; end; end", "class Live2; false && yield; end"].each do |s|
  eval(s)
rescue SyntaxError => e
  p e.message[/Invalid yield/]
end
