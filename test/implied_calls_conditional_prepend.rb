# A prepend made under a condition puts its module's methods in front of
# the class's own for the calls the language makes too: a `when`'s and a
# pattern's ===, deconstruct_keys, an interpolation's to_s, a
# destructuring's to_ary, a `for`'s each. Each asks the module's version
# while the condition holds, with or without a block parameter.
module P
  def ===(x, &b) = x == 2
  def deconstruct_keys(keys, &b) = { a: 2 }
  def to_ary = [2, 2]
  def each(&b) = [2].each(&b)
  def to_s = "p"
end
class K
  def ===(x) = x == 1
  def deconstruct_keys(keys) = { a: 1 }
  def to_ary = [1, 1]
  def each(&b) = [1].each(&b)
  def to_s = "k"
  prepend P if ENV["SPINEL_TEST_NO_PREPEND"] != "1"
end
class K2 < K; end
def tail(k) = case k; in {a: n} then n; end
def str(k) = "#{k}-#{k}"
k = K.new
k2 = K2.new
p tail(k), tail(k2), str(k), str(k2)
a, b = k
p [a, b]
for e in k; p e; end
p [k, k2].map { |x| case 2; when x then :h; else :m; end }
p(case [k]; in [{a: n}] then n; end)
p [(case 2; when k then 1; else 0; end) + (case 2; when k2 then 1; else 0; end)]

