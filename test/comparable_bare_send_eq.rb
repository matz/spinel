# spinel: share
# Bare send/public_send/__send__ of equality and comparison operators inside
# Comparable#<=> and Comparable methods: receiverless sends attach self, and
# Comparable#== guards === recursion alongside == and !=.

class K
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = send(:==, o) ? 0 : n
end

class KPub
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = public_send(:==, o) ? 0 : n
end

class KDunder
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = __send__(:==, o) ? 0 : n
end

class KStr
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = send("==", o) ? 0 : n
end

class KNe
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = send(:!=, o) ? n : 0
end

class KEqqSend
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = send(:===, o) ? 0 : n
end

class KEqqDirect
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = (self === o) ? 0 : n
end

class SubK < K
end

class SubKEq < K
  def ==(o) = o.is_a?(SubKEq) && n == o.n
end

module ModCmp
  include Comparable
  def <=>(o) = send(:==, o) ? 0 : n
end

class FromMod
  include ModCmp
  attr_reader :n
  def initialize(n) = @n = n
end

class Ord
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def <=>(o) = n <=> o.n
  def eq_s(o) = send(:==, o)
  def ne_s(o) = send(:!=, o)
  def eqq_s(o) = send(:===, o)
  def sp_s(o) = send(:<=>, o)
  def lt_s(o) = send(:<, o)
  def le_s(o) = send(:<=, o)
  def gt_s(o) = send(:>, o)
  def ge_s(o) = send(:>=, o)
  def bw_s(a, b) = send(:between?, a, b)
  def cl_s(a, b) = send(:clamp, a, b)
  def eq_splat(*a) = send(:==, *a)
end

class PrivCmp
  include Comparable
  attr_reader :n
  def initialize(n) = @n = n
  def eq_send(o) = send(:==, o)
  def eq_psend(o) = public_send(:==, o)
  private
  def <=>(o) = n <=> o.n
end

a = K.new(1)
p [K.new(1) == K.new(1), K.new(1) == K.new(2), K.new(0) == K.new(1), a == a]
p [K.new(1) != K.new(1), K.new(0) != K.new(1), a != a]
p [K.new(1) === K.new(1), K.new(0) === K.new(1), a === a]
p [K.new(-1) < K.new(2), K.new(1) < K.new(2), K.new(1) > K.new(2)]
p [K.new(1) == nil, K.new(1) == 1, 1 == K.new(1)]
p [[K.new(1)].include?(K.new(1)), [K.new(0)].include?(K.new(1)), [a].include?(a)]

p [KPub.new(1) == KPub.new(1), KPub.new(0) == KPub.new(1)]
p [KDunder.new(1) == KDunder.new(1), KDunder.new(0) == KDunder.new(1)]
p [KStr.new(1) == KStr.new(1), KStr.new(0) == KStr.new(1)]
p [KNe.new(1) == KNe.new(1), KNe.new(0) == KNe.new(1), KNe.new(1) != KNe.new(1), [KNe.new(1)].include?(KNe.new(1))]

eq1 = KEqqSend.new(1)
p [KEqqSend.new(1) == KEqqSend.new(1), KEqqSend.new(0) == KEqqSend.new(1), eq1 == eq1]
eq2 = KEqqDirect.new(1)
p [KEqqDirect.new(1) == KEqqDirect.new(1), KEqqDirect.new(0) == KEqqDirect.new(1), eq2 == eq2]

p [SubK.new(1) == SubK.new(1), SubK.new(0) == SubK.new(1), [SubK.new(1)].include?(SubK.new(1))]
p [SubKEq.new(1) == SubKEq.new(1), SubKEq.new(1) == SubKEq.new(2), SubKEq.new(1) <=> SubKEq.new(1), SubKEq.new(1) <=> SubKEq.new(2)]

fm = FromMod.new(1)
p [FromMod.new(1) == FromMod.new(1), FromMod.new(0) == FromMod.new(1), fm == fm]

o1, o2, o3 = Ord.new(1), Ord.new(2), Ord.new(3)
p [o1.eq_s(Ord.new(1)), o1.ne_s(o2), o1.eqq_s(Ord.new(1)), o1.sp_s(o2)]
p [o1.lt_s(o2), o1.le_s(o1), o2.gt_s(o1), o2.ge_s(o2)]
p [o2.bw_s(o1, o3), o3.bw_s(o1, o2), o1.cl_s(o2, o3).n, o3.cl_s(o1, o2).n]
p [o1.eq_splat(Ord.new(1)), o1.eq_splat(o2)]
p [o1.instance_eval { send(:==, Ord.new(1)) }, o1.instance_eval { send(:<, o2) }]
p [o2.instance_eval { send(:between?, o1, o3) }, o1.instance_eval { send(:clamp, o2, o3).n }]

p [PrivCmp.new(1).eq_send(PrivCmp.new(1)), PrivCmp.new(1).eq_psend(PrivCmp.new(1))]
