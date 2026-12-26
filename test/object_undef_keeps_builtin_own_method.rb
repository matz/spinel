# An undef in Object of a top-level def's name does not take away a
# builtin class's own method of that name (String#upcase, Array#first,
# Integer#succ): CRuby finds the builtin's method first on the chain.
def upcase = "top"
def first = :top
def succ = :top
class Object
  undef upcase
  undef_method :first
  undef succ
end

class String
  def a = upcase
  def b = self.upcase + upcase()
end

class Array
  def f = first
end

p "x".a
p "q".b
p "y".upcase
p [1, 2].f
p [3, 4].first
p 5.succ

# an undef in String itself still takes the method away
class String; undef upcase; end
p(("z".upcase rescue :gone))
