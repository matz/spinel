# A program that writes a method of the name keeps its own.
class Foo; def self.set_temporary_name(x) = "own #{x}"; end
class Bar < Foo; end
module Mo; def self.set_temporary_name(x) = "mo #{x}"; end
p Foo.set_temporary_name("a"), Bar.set_temporary_name("b"), Mo.set_temporary_name("c")
k = Foo
p k.set_temporary_name("d")
