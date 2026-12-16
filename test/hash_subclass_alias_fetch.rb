# An alias of Hash#fetch in a Hash subclass, called on a value of more than
# one class, passes its key, default and block to the builtin.
class Hwia < Hash
  alias_method :regular_fetch, :fetch
end

h = Hwia.new
h["a"] = 1
x = [h, [1, "a"], "abc"][ARGV.size]
p x.regular_fetch("a")
p x.regular_fetch("a", 7)
p x.regular_fetch("z", 7)
p x.regular_fetch("z") { |k| k * 2 }
p h.regular_fetch("a")
p h.regular_fetch("z", 8)
begin
  x.regular_fetch("z")
rescue KeyError => e
  p e.message
end
args = [["a"], ["a", 2, 3], []][ARGV.size]
begin
  x.regular_fetch(*args, 9, 9)
rescue ArgumentError => e
  p e.message
end
