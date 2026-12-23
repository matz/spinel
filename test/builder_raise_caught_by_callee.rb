def guard; yield; rescue; :rescued; end
guard do
  Foo = Class.new { def b = 1 }
  raise "x"
  class Foo; def k = 2; end
end
p Foo.new.b
p((Foo.new.k rescue :nok))
