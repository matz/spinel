while true
  Foo = Class.new { def b = 1 }
  break
  class Foo; def k = 2; end
end
p Foo.new.b
p((Foo.new.k rescue :nok))
