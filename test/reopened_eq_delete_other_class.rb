# spinel: gc-stress
# delete's result where another builtin class has the reopened ==: neither the elements nor the argument ask it, unless the argument is a Symbol.
class Symbol
  def ==(o) = o.to_s.eql?("1") || o.to_s.eql?("1.5")
end

def int_str(a) = a.delete("q")
def int_true(a) = a.delete(true)
def flt_str(a) = a.delete("q")
def flt_sym(a) = a.delete(:zz)

p [1, 2].delete("q"), [1, 2].delete(true), [1, 2].delete(2.0), [1, 2].delete(nil), [1, 2].delete(2)
p [1.5, 2.5].delete("q"), [1.5, 2.5].delete(true), [1.5, 2.5].delete(2), [1.5, 2.5].delete(nil), [1.5, 2.5].delete(2.5)
p [1, 2].delete(:zz), [1.5, 2.5].delete(:zz), [1, nil].delete(nil), ["a"].delete(1), [:a, :b].delete(1), [1, "b"].delete("b")
x = [1, 2].delete("q")
y = [1.5, 2.5].delete(true)
z = [1, 2].delete(:zz)
p x, y, z, x.nil?, y == nil, z == 1
p int_str([1, 2]), int_true([1, 2]), flt_str([1.5]), flt_sym([1.5, 2.5])
puts [1, 2].delete("q") ? "found" : "none"
p [[1, 2].delete("q"), [1.5].delete("q")]
a = [1, 2]
a.delete("q")
a.delete(:zz)
p a, a.delete("q") { |v| [v] }, a.delete(:zz) { |v| [v] }
