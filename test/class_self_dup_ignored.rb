class Foo; def self.dup = "cdup"; end
p Foo.dup
w = Foo
p w.dup
