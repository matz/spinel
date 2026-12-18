# A pattern's implied deconstruct and deconstruct_keys call the version
# live where the pattern runs, typed, boxed, nested, inherited, in a
# block and in a reopening loop, as the explicit call does.

class A
  def deconstruct = [:a]
end
class B < A; end
class C < B; end
def t(o)
  case o
  in [s] then s
  else :none
  end
end
os = [A.new, B.new, C.new, nil, 3]
p os.map { |o| t(o) }
class B
  def deconstruct = [:b]
end
p os.map { |o| t(o) }
b = B.new
p t(b)
class C
  def deconstruct = [:c]
end
p os.map { |o| t(o) }

class Pt
  def deconstruct = [1, 2]
end
f = ->(o) {
  case o
  in [[a, b], c] then [a, b, c]
  in [a, b] then a + b
  else 0
  end
}
o = Pt.new
p f.(o), f.([o, 3])
class Pt
  def deconstruct = [10, 20]
end
p f.(o), f.([o, 3])
p [o, o].map { |x| x in [10, _] }

class Pk
  def deconstruct_keys(k) = { x: 1 }
end
class Qk
  def deconstruct_keys(k) = { x: :q }
end
def k(o)
  case o
  in { x: Integer => v } then v
  in { x: } then [:other, x]
  else :none
  end
end
ks = [Pk.new, Qk.new, nil]
p ks.map { |o| k(o) }
pk = Pk.new
class Pk
  def deconstruct_keys(k) = { x: 2 }
end
p ks.map { |o| k(o) }, k(pk)

class Lp
  def deconstruct = [1, 2]
end
lp = Lp.new
r = []
3.times do |i|
  r << (case lp
        in [a, b] then a * b
        else :no
        end)
  if i == 0
    class Lp
      def deconstruct = [5, 6]
    end
  end
end
p r

# a version taking a block parameter, and keys an Array parameter takes
class Bp
  def deconstruct(&b) = [1]
  def deconstruct_keys(keys, &b) = { a: 1 }
end
bp = [Bp.new, 1][0]
bpt = Bp.new
p(case bp; in [n] then n; else :no; end, case bp; in {a: n} then n; else :no; end)
p(case bpt; in [n] then n; else :no; end, case bpt; in {a: n} then n; else :no; end)
p((bpt in [1]), (bpt in {a: 1}))
class Bp
  def deconstruct = [2]
  def deconstruct_keys(keys) = { a: 2 }
end
p(case bp; in [n] then n; else :no; end, case bp; in {a: n} then n; else :no; end)
p(case bpt; in [n] then n; else :no; end, case bpt; in {a: n} then n; else :no; end)
p((bpt in [2]), (bpt in {a: 2}))

class Ka
  def deconstruct_keys(keys) = { a: keys.size }
end
p Ka.new.deconstruct_keys([:x, :y])
ka = [Ka.new, 1][0]
p(case ka; in {a: n} then n; else :no; end, case Ka.new; in {a: n} then n; else :no; end)
class Ka
  def deconstruct_keys(keys) = { a: 10 }
end
p(case ka; in {a: n} then n; else :no; end)

# a typed subject's block-taking version, in a method body's tail and in a
# block
class Bq
  def deconstruct_keys(keys, &b) = { a: 1 }
  def deconstruct(&b) = [1]
end
def bq_keys(x) = case x; in {a: n} then n; else :no; end
p bq_keys(Bq.new)
[Bq.new].each { |e| p(case e; in [n] then n; else :no; end) }
class Bq
  def deconstruct_keys(keys) = { a: 2 }
  def deconstruct = [2]
end
p bq_keys(Bq.new)
[Bq.new].each { |e| p(case e; in [n] then n; else :no; end) }
