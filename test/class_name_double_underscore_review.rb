module M
  class Foo__Bar; X = 5; end
  class Foo; class Bar; X = 6; end; end
end
n = M::Foo__Bar
p n::X
m = M::Foo::Bar
p m::X
p M::Foo__Bar.name, M::Foo::Bar.name
