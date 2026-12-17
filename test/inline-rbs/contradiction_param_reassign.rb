# spinel: not-cruby -- a parameter its annotation declares that the body reassigns is refused
# A parameter declared String that the method's body assigns an Integer, or
# an object of the program, is reported as the annotation's, at the store.
class Foo; end

# @rbs (String) -> bool
def f(s)
  s = 1
  s == 1
end

# @rbs (String) -> bool
def g(s)
  s = Foo.new if ARGV.size > 99
  s == "a"
end

p f("a")
p g("a")
