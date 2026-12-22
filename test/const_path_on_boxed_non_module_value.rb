# A constant path read through a boxed parent that holds no class or module
# raises CRuby's TypeError naming the value; a boxed class reads its own
class Foo; Y = 7; end
xs = [String, "a", nil, 3, Foo, :s]
xs.each_index { |i| p((xs[i]::Y rescue [$!.class, $!.message])) }
p((xs[1]::String rescue [$!.class, $!.message]))
p((xs[3]::Foo rescue [$!.class, $!.message]))
p xs[4]::Y
def f(k) = k::Y
p((f("b") rescue [$!.class, $!.message]))
p f(Foo)
p defined?(xs[1]::Y)
