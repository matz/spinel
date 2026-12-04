# `r.method(name)` with a name only the run time knows, on a value that may be
# a builtin as well as an object of the program, finds the builtin's method.
class Rec
  def title(a, b = 1) = a
end

def params(r, s) = r.method(s).parameters
def arity(r, s) = r.method(s).arity

p params(Rec.new, :title)
p params("x", [:center, :upcase][ARGV.size])
p arity([1], [:push, :size][ARGV.size])
p arity({ a: 1 }, [:size, :fetch][ARGV.size])
begin
  params("x", [:nope, :upcase][ARGV.size])
rescue NameError => e
  p e.class
end
