# const_get with a builtin class's name written out returns the class, for
# an exception class and the other classes CRuby defines at boot.
p Object.const_get(:StandardError).new("m").message
p Object.const_get("ArgumentError").ancestors.include?(StandardError)
begin
  raise Object.const_get(:ArgumentError), "boom"
rescue => e
  p e.class, e.message
end
x = Object.const_get(:ZeroDivisionError)
begin
  1 / 0
rescue x => e
  p e.class
end
p Object.const_get(:Time).now.class
p Object.const_get(:Struct).new(:a).new(1).a
p Object.const_get(:Proc), Object.const_get(:Thread), Object.const_get("Exception")
p Object.const_get(:Rational), Object.const_get(:Complex), Object.const_get(:Fiber)
p Kernel.const_get(:StandardError), Comparable.const_get(:KeyError)
class StandardError
  def x = 1
end
p Object.const_get(:StandardError).new.x
class Foo
end
p Object.const_get(:Foo)
p((Object.const_get(:Nope) rescue [$!.class, $!.message]))
