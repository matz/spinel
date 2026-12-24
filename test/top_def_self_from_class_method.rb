def uses_self = self.to_s
class Foo; def self.go = uses_self; end
p Foo.go
