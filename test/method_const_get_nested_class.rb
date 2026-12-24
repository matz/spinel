module NS
  class Foo
    A = 1
    def self.get = [:A].map(&method(:const_get))
  end
end
class Foo
  A = 2
end
p NS::Foo.get
p Foo::A
