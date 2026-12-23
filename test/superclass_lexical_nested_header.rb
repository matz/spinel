# `class Foo < Foo` in a module nested in B names B::Foo, the nearest
# lexical one, where B's body opens it unconditionally; under a condition
# with no other Foo in the program, the one header names it.
class Foo
end
module B
  class Foo
    def base = :b
  end
  module C
    class Foo < Foo; end
  end
end
p B::C::Foo.superclass
p B::C::Foo.new.base

module D
  if ARGV.empty? then class Bar
    def base = :d
  end end
  module E
    class Baz < Bar; end
  end
end
p D::E::Baz.superclass
p D::E::Baz.new.base
