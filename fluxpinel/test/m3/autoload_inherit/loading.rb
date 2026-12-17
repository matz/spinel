$res = [C2.autoload?(:Foo), C2.autoload?(:Foo, false), M.autoload?(:Foo)]

class C2
  Foo = 1
end
