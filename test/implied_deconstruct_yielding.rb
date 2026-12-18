# A deconstruct or deconstruct_keys that yields: a pattern calls it with no
# block, so block_given? is false there, while a written call with a block
# still yields. Typed, boxed and nil subjects, nested patterns, a subclass,
# a version replaced later, and a method's tail.

class P
  def deconstruct_keys(keys) = block_given? ? yield(keys) : { a: 1, b: [3, 4] }
  def deconstruct = block_given? ? yield : [1, 2]
end

class S < P
  def deconstruct_keys(keys) = block_given? ? yield(keys) : { a: 2, b: [5, 6] }
end

class T < P; end

def keys_of(x) = case x; in {a: Integer => a, b: [_, n]} then [a, n]; else :no; end

def arr_of(x)
  case x
  in [Integer => a, *rest] then [a, rest]
  else :no
  end
end

x = P.new
p(case x; in {a: n} then n; else :no; end)
p(case x; in [n, m] then n + m; else :no; end)
p x.deconstruct_keys([:a]) { |k| { a: k } }
p x.deconstruct { [7] }

[P.new, S.new, T.new, 9, nil].each do |v|
  p [keys_of(v), arr_of(v)]
end

w = [nil, P.new][0]
p(case w; in {a: n} then n; else :no; end)
p(case w; in [n, *] then n; else :no; end)

p(case [P.new, 0]; in [{a: 1}, _] then :nested; else :no; end)
p(case({k: P.new}); in {k: [1, *rest]} then rest; else :no; end)

s = (case x; in {a: n} then n; else 0; end) + (case x; in [m, *] then m; else 10; end)
p s

class V
  def deconstruct_keys(keys) = block_given? ? yield : { v: 1 }
end
vs = [V.new, 0]
p(case vs[0]; in {v: n} then n; else :no; end)
class V
  def deconstruct_keys(keys) = { v: 2 }
end
p(case vs[0]; in {v: n} then n; else :no; end)
