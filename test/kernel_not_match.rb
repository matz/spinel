# Kernel#!~ is !(a =~ b): an object without =~ raises NoMethodError, and nil's answer is true.
class O; end
def f
  yield
rescue NoMethodError => e
  puts e.message
end
f { p O.new !~ nil }
f { p 1 !~ /b/ }
f { p 1.5 !~ 1 }
f { p [1] !~ nil }
f { p (1..2) !~ "a" }
f { p String !~ nil }
def g(x) = x !~ /b/
f { p g(O.new) }
f { p g(nil) }
def h(x) = x !~ nil
f { p h([2, nil][ARGV.size]) }
p "abc" !~ /b/, $~[0]
p :abc !~ /z/, $~
p nil !~ 1
# defined? reads the call without running it
x = 42
p defined?(x !~ 2), defined?((x !~ 2)), defined?([x !~ 2]), defined?(x !~ Nope), defined?(x.nope !~ 1)
