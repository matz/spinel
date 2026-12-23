# A builtin reopened with the other keyword raises TypeError, as does one
# of the runtime's own Ruby files (ObjectSpace); the same keyword reopens.
def t(src)
  eval(src)
  p :ok
rescue TypeError => e
  p e.message
end
t "class Math; end"
t "class Kernel; end"
t "module String; end"
t "module Integer; end"
t "class Comparable < Object; end"
t "class ObjectSpace; end"
t "module Comparable; end"
t "class Array; end"
t "module Math; end"
t "module ObjectSpace; end"

# a constant that the program assigns is the program's: the message names the line
def a(src)
  eval(src.gsub(";", "\n"), nil, "ev.rb")
  p :ok
rescue TypeError => e
  p e.message
end
a "Set = 5; class Set; end"
Object.send(:remove_const, :Set)
a "Set = Module.new; class Set; end"
Object.send(:remove_const, :Set)
a "Object.const_set(:Set, 1); class Set; end"
a "ObjectSpace = Class.new; module ObjectSpace; end"
a "ObjectSpace = 5; class ObjectSpace; end"
Object.send(:remove_const, :ObjectSpace)
a "module ObjectSpace; end; class ObjectSpace; end"
