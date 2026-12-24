class Object; private def top = "t"; end
p((Integer.top rescue $!.class))
p((String.top rescue $!.class))
p((Comparable.top rescue $!.class))
p((Class.new.top rescue $!.class))
class Foo; end
p((Foo.top rescue $!.class))
p Integer.send(:top)
p((Integer.respond_to?(:top)))
p((Integer.public_send(:top) rescue $!.class))
p((1.top rescue $!.class))
p((Object.top rescue $!.class))
p((Kernel.top rescue $!.class))
v = Integer
p((v.top rescue $!.class))
[Integer, Foo, Comparable, Math].each { |k| p((k.top rescue $!.class)) }
