# A top-level def under a bare `public` is Object's public method: on a
# receiver declared as Base, a subclass's own method of the name answers
# for an instance of the subclass, with its own defaults.
public
def hi(a = 1) = "top#{a}"
class Foo; end
class Sub < Foo; def hi(a = 2) = a * 10; end
class Sub2 < Foo; end
class Deep < Sub; end
module M; def hi(a = 3) = "m#{a}"; end
class Inc < Foo; include M; end
#: (Foo) -> void
def go(x)
  p x.hi
  p x.hi(7)
end
[Foo.new, Sub.new, Sub2.new, Deep.new, Inc.new].each { |o| go(o) }
