# beside an object's own const_set and method_missing
class Opts
  def initialize = @h = {}
  def const_set(*a) = (@h[a[0]] = a[1..]; a.size)
  def go(*a) = const_set(*a)
end
class Ghost
  def method_missing(n, *a) = [n, a]
  def respond_to_missing?(*) = true
end
class A; end
GHOST = Ghost.new
OPTS = Opts.new
l = [1, 2, 3]
p OPTS.const_set(*l), OPTS.go(*l), OPTS.go(*[]), Opts.new.const_set(*[1, 2, 3, 4])
p GHOST.const_set(*l), GHOST.const_set(*[:A, 1])
A.const_set(*[:N, 1])
p A::N
A.const_set(*["Dyn", 2].reverse.reverse)
p A.constants.sort
