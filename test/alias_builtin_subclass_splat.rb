# A splat into an alias of a builtin's method in an Array, Hash or String
# subclass spreads, on a receiver of the class and on one of several classes.
class Params < Hash
  alias_method :get, :fetch
  alias_method :put, :store
end
h = Params.new
h.put(*[:a, 1])
p h.get(*[:a])
p h.get(*[:zz, 9])
p h.get(:a)
p(h.get(*[:q]) { |k| k.to_s })
args = ARGV.empty? ? [:a] : [:b, 2]
p h.get(*args)
args2 = ARGV.empty? ? [:q, 5] : [:a]
p h.get(*args2)
begin
  h.get(*[:nope])
rescue KeyError => e
  puts e.message
end

class Other
  def get(*a) = [:other, *a]
end
[h, Other.new].each { |x| p x.get(*[:a]) }
[h, Other.new].each { |x| p(x.get(*[:zz]) { |k| "dflt #{k}" }) }

class Lst < Array
  alias_method :ins, :insert
  alias_method :at2, :values_at
end
l = Lst.new([1, 2, 3])
l.ins(*[1, :x])
p l
p l.at2(*[0, 2])

class Nm < String
  alias_method :sub2, :sub
end
p Nm.new("hello").sub2(*["l", "L"])
