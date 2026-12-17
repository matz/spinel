# A send of a name the run picks, with a Class or a Module for its argument:
# the arms that take an Array (product, zip) raise the TypeError naming its
# class, and an Integer Array's delete finds nothing to delete.
m = [:push, :first][ARGV.size]
p ["a"].send(m, Integer)
p [1].send(m, Integer)
class K; end
p ["a"].send(m, K)
[[:product, Integer], [:zip, Integer], [:product, Comparable], [:zip, K]].each do |meth, arg|
  begin
    p ["a"].public_send(meth, arg)
  rescue TypeError => e
    p [e.class, e.message]
  end
end
def f(a, op, b) = a.send(op, b)
p f(["a"], :push, Integer)
p f(["a"], :push, 1)
p f([1], :delete, Integer)
p f([1, 2], :delete, "x")
