# `x.send(:m)` on a builtin value runs the method that a reopened builtin
# class defines, not the top-level def of the same name (a private method
# of Object).
def foo = :top
p nil.send(:foo)
class NilClass; def foo = :nilfoo; end
class TrueClass; def foo = :tr; end
class Exception; def foo = :ex; end
p nil.send(:foo)
p true.send(:foo)
p false.send(:foo)
p RuntimeError.new.send(:foo), Exception.new.__send__(:foo)

class Integer; def foo = :int; end
class String; def foo = :str; end
class Symbol; def foo = :sym; end
class Float; def foo = :fl; end
class Array; def foo = :arr; end
p 1.send(:foo), "s".send(:foo), :a.send(:foo), 1.5.send(:foo), [1].send(:foo)
x = [nil, 1, "s"][ARGV.size]
p x.send(:foo), x.public_send(:foo), x.__send__(:foo)

def baz = :top
class TrueClass; def baz = :t; end
class FalseClass; def baz = :f; end
v = [true, false][ARGV.size]
p true.send(:baz), false.send(:baz), v.send(:baz)

def qux = :top
class NilClass; private def qux = :priv; end
p nil.send(:qux)
p (nil.public_send(:qux) rescue $!.class)

def hi = :top
p 2.send(:hi)
class Integer; def hi = :ih; end
p 2.send(:hi)
