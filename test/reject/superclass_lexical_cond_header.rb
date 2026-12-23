# `class Foo < Foo` in a module nested in B names B::Foo where B's body
# opened it, and the top-level Foo where the `if` around B::Foo's header
# did not run: the run picks the superclass, which is refused.
class Foo
end
module B
  if ARGV.empty? then class Foo
    def base = :b
  end end
  module C
    class Foo < Foo; end
  end
end
p B::C::Foo.superclass
