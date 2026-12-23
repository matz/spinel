# A constant path read through a value that is no class or module raises
# CRuby's TypeError naming the value, whatever the leaf names
S = "a"
p((S::Y rescue [$!.class, $!.message]))
p((S::String rescue [$!.class, $!.message]))
class C; FOO = "s"; N = 3; end
p((C::FOO::X rescue [$!.class, $!.message]))
p((C::N::X rescue [$!.class, $!.message]))
x = "loc"
p((x::Y rescue [$!.class, $!.message]))
def m = [1]
p((m::Z rescue [$!.class, $!.message]))
y = 5
p((y::String rescue [$!.class, $!.message]))
p((nil::Foo rescue [$!.class, $!.message]))
h = {a: 1}
p((h::Foo rescue [$!.class, $!.message]))
p defined?(S::Y)
p C::N
