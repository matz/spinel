class RuntimeError; def self.name = "RTE"; end
e = (raise "x" rescue $!)
p e.class.name
p RuntimeError.name
class Foo; def self.name = "FooN"; end
p Foo.new.class.name
