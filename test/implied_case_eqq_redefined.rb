# A when clause's and a pattern's implied === call the version live where
# they run, an object's own and a class's self.===, boxed, inherited, in a
# block, two in one statement and in a reopening loop, as the explicit
# call does.

class Mt
  def initialize(v) = @v = v
  def ===(o) = o == @v
end
X = Mt.new(1)
Y = Mt.new(2)
def two(x) = [(case x when X then :x else :- end), (case x when Y then :y else :- end)]
l = ->(v) {
  case v
  when X then :hit
  else :miss
  end
}
p two(1), two(2), [1, 2].map(&l)
class Mt
  def ===(o) = o != @v
end
p two(1), two(2), [1, 2].map(&l)

class Lp
  def ===(o) = o == 0
end
LM = Lp.new
r = []
3.times do |i|
  r << (case i when LM then :hit else :miss end)
  if i == 0
    class Lp
      def ===(o) = o == 2
    end
  end
end
p r

class Sm
  def self.===(o) = o.is_a?(Integer) && o < 5
end
class Sub < Sm; end
module Md
  def self.===(o) = o == :m
end
def t(v)
  r = []
  r << (case v
        in Sm | Md then :alt
        else :no
        end)
  r << (case v
        in Sm => x then [:cap, x]
        else :no
        end)
  r << (case [v]
        in [Sub] then :sub
        else :no
        end)
  r << (case {k: [[v]]}
        in {k: [[Sm]]} then :deep
        else :no
        end)
  r << (case v
        when Sub, Md then :when
        else :no
        end)
  r << (v in Sm)
  r
end
p t(1), t(9), t(:m)
class Sm
  def self.===(o) = o.is_a?(Integer) && o > 5
end
module Md
  def self.===(o) = o == :n
end
p t(1), t(9), t(:m), t(:n)

# a when listing more than 16 values, and an `in` clause with a guard
class Mq
  def ===(x) = x == 1
end
mq = [Mq.new, 0][0]
p(case 1; when nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, mq then :hit; else :miss; end)
class Kq
  def self.===(x) = x == 1
end
flag = [true, false][0]
p(case 1; in Kq if flag then :k; else :no; end, case 1; in Kq unless !flag then :k; else :no; end)
class Mq
  def ===(x) = x == 2
end
class Kq
  def self.===(x) = x == 2
end
p(case 1; when nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, nil, mq then :hit; else :miss; end)
p(case 2; in Kq if flag then :k; else :no; end)

# versions of === and self.=== taking a block parameter
class Bm
  def ===(x, &b) = x == 1 || x == [1, 2] || x.equal?(self)
end
class Bk
  def self.===(x, &b) = x == 1
end
bm = Bm.new
bmb = [bm, 0][0]
p(case 1; when bm then :int; else :no; end,
  case [1, 2]; when bm then :ary; else :no; end,
  case bm; when bm then :obj; else :no; end,
  case 1; when bmb then :box; else :no; end,
  case 1; when Bk then :cls; else :no; end)
class Bm
  def ===(x) = x == 2
end
class Bk
  def self.===(x) = x == 2
end
p(case 2; when bm then :int; else :no; end,
  case 2; when bmb then :box; else :no; end,
  case 2; when Bk then :cls; else :no; end)

# inline-RBS nullable scalar and String parameters on === and self.===
class Rm
  #: (Integer?) -> bool
  def ===(x, &b) = x == 1
end
class Rks
  #: (String) -> bool
  def self.===(x, &b) = x == "hi"
end
class Rki
  #: (Integer?) -> bool
  def self.===(x, &b) = x == 1
end
rm = Rm.new
rmb = [rm, 0][0]
p(case 1; when rm then :hit; else :no; end,
  case 1; when rmb then :box; else :no; end,
  case "hi"; when Rks then :ks; else :no; end,
  case 1; when Rki then :ki; else :no; end)
class Rm
  #: (Integer?) -> bool
  def ===(x) = x == 2
end
class Rks
  #: (String) -> bool
  def self.===(x) = x == "bye"
end
class Rki
  #: (Integer?) -> bool
  def self.===(x) = x == 2
end
p(case 2; when rm then :hit; else :no; end,
  case 2; when rmb then :box; else :no; end,
  case "bye"; when Rks then :ks; else :no; end,
  case 2; when Rki then :ki; else :no; end)

# optional numeric subjects in case/in preserve the nil flag for class ===
class OptIntNil
  #: (Integer?) -> bool
  def self.===(x) = x.nil?
end
class OptIntBoxNil
  def self.===(x) = x.nil?
end
class OptFltNil
  #: (Float?) -> bool
  def self.===(x) = x.nil?
end
class OptFltBoxNil
  def self.===(x) = x.nil?
end
#: (Integer?) -> Array[bool]
def match_opt_int(x)
  [
    (case x; in OptIntNil then true; else false; end),
    (case x; in OptIntBoxNil then true; else false; end),
  ]
end
#: (Float?) -> Array[bool]
def match_opt_flt(x)
  [
    (case x; in OptFltNil then true; else false; end),
    (case x; in OptFltBoxNil then true; else false; end),
  ]
end
p(match_opt_int(nil), match_opt_int(0), match_opt_int(5))
p(match_opt_flt(nil), match_opt_flt(0.0), match_opt_flt(1.5))

#: (Class, Integer?) -> bool
def cls_eqq_opt_int(k, x) = k === x
#: (Class, Float?) -> bool
def cls_eqq_opt_flt(k, x) = k === x
p [cls_eqq_opt_int(OptIntNil, nil), cls_eqq_opt_int(OptIntBoxNil, nil), cls_eqq_opt_int(Integer, nil)]
p [cls_eqq_opt_int(OptIntNil, 0), cls_eqq_opt_int(OptIntBoxNil, 0), cls_eqq_opt_int(Integer, 0)]
p [cls_eqq_opt_flt(OptFltNil, nil), cls_eqq_opt_flt(OptFltBoxNil, nil), cls_eqq_opt_flt(Float, nil)]
p [cls_eqq_opt_flt(OptFltNil, 0.0), cls_eqq_opt_flt(OptFltBoxNil, 0.0), cls_eqq_opt_flt(Float, 0.0)]

# a String self.=== typed by RBS: a literal, a built String, a subclass, and
# an `in` clause
class Sq
  #: (String) -> bool
  def self.===(x) = x == "hi"
end
class Sq2 < Sq; end
sq = +"h"
sq << "i"
p(case "hi"; when Sq then :lit; else :no; end, case sq; when Sq then :buf; else :no; end,
  case "hi"; when Sq2 then :sub; else :no; end, case "hi"; in Sq then :in; else :no; end)

# an optional Integer subject in nested patterns and a predicate
class Nq
  def self.===(x) = x.nil?
end
#: (Integer?) -> Array[bool]
def nq(x) = [(case [x]; in [Nq] then true; else false; end), (case {a: x}; in {a: Nq} then true; else false; end),
             (case x; in String | Nq then true; else false; end), (x in Nq)]
p nq(nil), nq(1)


# with no === of its own, a `when` value or a pin runs the == live there
class EqLater
  def ==(x) = true
end
el = EqLater.new
p(case 1; when el then :hit; else :miss; end)
p(case 1; in ^el then :hit; else :miss; end)
class EqLater
  def ==(x) = false
end
p(case 1; when el then :hit; else :miss; end)
p(case 1; in ^el then :hit; else :miss; end)

# a class held in a variable: `when k` runs the self.=== live at the when
class KLater
  def self.===(x) = x == 1
end
class LLater
  def self.===(x) = x == 2
end
def kt(k, v) = (case v; when k then :a; else :b; end)
kv = KLater
p(case 1; when kv then :a; else :b; end)
p kt(KLater, 1), kt(LLater, 2), kt(LLater, 1)
class KLater
  def self.===(x) = x == 3
end
p(case 1; when kv then :a; else :b; end)
p(case 3; when kv then :a; else :b; end)
p kt(KLater, 3)
