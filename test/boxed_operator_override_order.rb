# Boxed operator and protocol hooks (+, ==, <=>, eql?, hash, coerce, []=,
# Comparable ==, undef, reopened Integer#+, module-reopened ops) honor
# method override order before and after reopenings.

class Box
  attr_reader :v
  def initialize(v) = @v = v
  def +(o) = @v + (o.is_a?(Box) ? o.v : o)
  def <=>(o) = @v <=> o.v
  def ==(o) = @v == o.v
  def eql?(o) = @v == o.v
  def hash = @v
  def coerce(o) = [Box.new(o), self]
  def [](k) = @v + k
  def []=(k, v); @v = k + v; end
  def ===(o) = o == @v
end

arr = [Box.new(1), Box.new(2), 0]
a = arr[0]
b = arr[1]
h1 = {}
h1[a] = :first
p [:before_plus, a + 10, a[5], a === 1]
p [:before_eq, a == b, [a].include?(b)]
p [:before_cmp, [b, a].sort.map(&:v)]
p [:before_eql, a.eql?(b), [a, b].uniq.size, h1[b]]
p [:before_coerce, (10 + a)]
a[1] = 2
p [:before_aset, a.v]

class Box
  def +(o) = @v + (o.is_a?(Box) ? o.v : o) + 100
  def <=>(o) = o.v <=> @v
  def ==(o) = true
  def eql?(o) = true
  def hash = 0
  def coerce(o) = [Box.new(o + 50), self]
  def [](k) = @v + k + 200
  def []=(k, v); @v = k + v + 1000; end
  def ===(o) = true
end

h2 = {}
h2[a] = :second
p [:after_plus, a + 10, a[5], a === 999]
p [:after_eq, a == b, [a].include?(b)]
p [:after_cmp, [b, a].sort.map(&:v)]
p [:after_eql, a.eql?(b), [a, b].uniq.size, h2[b]]
p [:after_coerce, (10 + a)]
a[1] = 2
p [:after_aset, a.v]

# Single late definitions of == and + (Object#== and NoMethodError before reopening).
class Late
  attr_reader :v
  def initialize(v) = @v = v
end

la = [Late.new(7), 0][0]
lb = [Late.new(7), 0][0]
p [:late_before, la == lb, [la].include?(lb), (la + 1 rescue :no_plus)]

class Late
  def ==(o) = o.is_a?(Late) && @v == o.v
  def +(o) = @v + o
end

p [:late_after, la == lb, [la].include?(lb), la + 1]

# Comparable deriving boxed == and sort from a versioned <=>.
class Score
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = @n <=> o.n
end

sa = [Score.new(1), 0][0]
sa2 = [Score.new(1), 0][0]
sb = [Score.new(2), 0][0]
p [:comp_before, sa == sa2, sa == sb, [sb, sa].sort.map(&:n)]

class Score
  def <=>(o) = o.n <=> @n
end

p [:comp_after, sa == sa2, sa == sb, [sb, sa].sort.map(&:n)]

# Operator defined then undefined.
class Ephemeral
  def +(o) = o + 1
end

e = [Ephemeral.new, 0][0]
p [:eph_before, e + 5]

class Ephemeral
  undef +
end

p [:eph_after, (e + 5 rescue :undeffed)]

# Module-included operator redefined in module reopening.
module ModAdd
  def +(o) = o * 2
end

class ModBox
  include ModAdd
end

mb = [ModBox.new, 0][0]
p [:mod_before, mb + 3]

module ModAdd
  def +(o) = o * 20
end

p [:mod_after, mb + 3]

# Reopened Float#* on a boxed receiver (including &blk on one version).
class Float
  alias orig_mul_op *
  def *(o, &b) = orig_mul_op(o) + 1.0
end

def poly_mul(x, y) = x * y
p [:flt_before, poly_mul([2.0, "a"][0], 3.0)]

class Float
  def *(o) = orig_mul_op(o) + 100.0
end

p [:flt_after, poly_mul([2.0, "a"][0], 3.0)]

# Late / undefined / mixed-return coerce on boxed operands.
class LateCoerce
  attr_reader :v
  def initialize(v) = @v = v
end

lc = [LateCoerce.new(3), 0][0]
p [:lcoerce_before, (10 + lc rescue :type_err)]

class LateCoerce
  def coerce(o) = [o, @v]
end

p [:lcoerce_v1, 10 + lc]

class LateCoerce
  def coerce(o) = [o.to_f, @v.to_f + 0.5]
end

p [:lcoerce_v2, 10 + lc]

class LateCoerce
  undef coerce
end

p [:lcoerce_undef, (10 + lc rescue :type_err)]

# Comparable with <=> taking &blk and late == override.
class CompLateEq
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o, &b) = @n <=> o.n
end

ca = [CompLateEq.new(5), 0][0]
cb = [CompLateEq.new(5), 0][0]
cc = [CompLateEq.new(9), 0][0]
p [:cle_before, ca == cb, ca == cc]

class CompLateEq
  def ==(o) = false
end

p [:cle_after, ca == cb, ca == cc]

# Struct with late == (double late), late hash/eql?, and Exception with late ==.
Pair = Struct.new(:x, :y)
pa = [Pair.new(1, 2), 0][0]
pb = [Pair.new(1, 2), 0][0]
pc = [Pair.new(1, 9), 0][0]
p [:struct_eq_before, pa == pb, pa == pc, [pa].include?(pb)]

class Pair
  def ==(o) = o.is_a?(Pair) && x == o.x
end

p [:struct_eq_v1, pa == pb, pa == pc, [pa].include?(pc)]

class Pair
  def ==(o) = false
end

p [:struct_eq_v2, pa == pb, pa == pc, [pa].include?(pb)]

KeyPair = Struct.new(:a, :b)
ka = [KeyPair.new(1, 2), 0][0]
kb = [KeyPair.new(1, 3), 0][0]
kc = [KeyPair.new(1, 2), 0][0]
kh1 = {}
kh1[ka] = :ok
p [:struct_hk_before, kh1[kc], kh1[kb]]

class KeyPair
  def hash = a
  def eql?(o) = o.is_a?(KeyPair) && a == o.a
end

kh2 = {}
kh2[ka] = :ok
p [:struct_hk_after, kh2[kc], kh2[kb]]

class LateExc < StandardError; end
ea = [LateExc.new("boom"), 0][0]
eb = [LateExc.new("boom"), 0][0]
ec = [LateExc.new("other"), 0][0]
p [:exc_eq_before, ea == eb, ea == ec, [ea].include?(eb)]

class LateExc
  def ==(o) = o.is_a?(LateExc)
end

p [:exc_eq_after, ea == eb, ea == ec, [ea].include?(ec)]

# Plain class with late <=> (sort raises ArgumentError before, sorts after).
class LateCmp
  attr_reader :n
  def initialize(n) = @n = n
end

lca = [LateCmp.new(3), 0][0]
lcb = [LateCmp.new(1), 0][0]
p [:lcmp_before, ([lca, lcb].sort rescue :arg_err)]

class LateCmp
  def <=>(o) = @n <=> o.n
end

p [:lcmp_after, [lca, lcb].sort.map(&:n)]

# Single late === on a class with == (and a subclass defining ===).
class CaseBase
  attr_reader :n
  def initialize(n) = @n = n
  def ==(o) = o.is_a?(CaseBase) && @n == o.n
end

class CaseSub < CaseBase
  def ===(o) = o == :sub_hit
end

def case_hit(pat, val)
  case val
  when pat then true
  else false
  end
end

ba = [CaseBase.new(4), 0][0]
bb = [CaseBase.new(4), 0][0]
bc = [CaseBase.new(9), 0][0]
bs = [CaseSub.new(4), 0][0]
p [:case_before, case_hit(ba, bb), case_hit(ba, bc), case_hit(bs, :sub_hit), case_hit(bs, bb)]

class CaseBase
  def ===(o) = o == :base_hit
end

p [:case_after, case_hit(ba, bb), case_hit(ba, :base_hit), case_hit(bs, :sub_hit)]

# Dead versioned operator is not resurrected by integer arithmetic.
class DeadXor
  def ^(o) = eval("o")
  def ^(o) = eval("o + 1")
end

_dead = DeadXor.new
p [:arith_ok, 3 ^ 5]
