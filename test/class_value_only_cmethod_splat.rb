# A builtin class method called with a splat on a value that only ever holds classes, and one CRuby has beside the rows (Enumerator.product).
def prod(t, *a) = t.product(*a)
p prod(Enumerator, [1, 2], [3]).to_a
p prod([1, 2], [3, 4])
p prod(Enumerator).to_a

def only_class(t, *a) = t.product(*a)
p only_class(Enumerator, [1, 2], [3]).to_a

def root(m, *a) = m.sqrt(*a)
p root(Math, 4)
p root(Integer, 17)
begin
  root(Math, 1, 2)
rescue ArgumentError => e
  puts e.message
end

def union(k, *a) = k.union(*a)
p union(Regexp, "a", "b")
p union(Regexp)

# (beside a class of the program's that has the method)
class Tree
  def self.union(*a) = [:tree, a]
end
def either(k, *a) = k.union(*a)
p either(Regexp, "a", "b")
p either(Tree, 1, 2)

# (a class that does not have it)
def missing(k, *a) = k.sqrt(*a)
begin
  p missing(Math, 9)
  missing(String, 4)
rescue NoMethodError => e
  puts e.message
  p e.args
end

# (with a block that may be nil)
def fwd(t, *a, &b) = t.product(*a, &b)
p fwd(Enumerator, [1, 2], [3]).to_a
p fwd(Enumerator, [1, 2], [3]) { |x| p x }
p fwd([1, 2], [3, 4])
