class Foo; def self.===(o) = true; end
a = [1, 2]
p Foo === a
p Foo === "s"
p Foo === 5
case a
when Foo then puts "foo"
when Array then puts "arr"
end
