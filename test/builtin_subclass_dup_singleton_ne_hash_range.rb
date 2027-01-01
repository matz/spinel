# spinel: share
# Regression coverage for self != typed Hash and non-Integer Range
# subclasses with subclass or singleton != overrides.
class HashCmp < Hash
  def check(o) = self != o
end
class HashSubOnly < Hash
  def check(o) = self != o
end
class SubHashOnly < HashSubOnly
  def !=(o) = :sub_ne
end
class HashBool < Hash
  def check(o) = self != o
end
class WordHash < String
  def check(o) = self != o
end

hc = HashCmp.new
def hc.==(o) = false
def hc.!=(o) = :sg_ne
sh = { "a" => 1 }
yh = { a: 1 }
p [hc.check(sh), hc != sh, hc.dup.check(sh), hc.check(yh), hc != yh]

hb = HashBool.new
def hb.!=(o) = false
p [hb.check(sh), hb != sh, hb.dup.check(sh)]

hs = SubHashOnly.new
p [hs.check(sh), hs != sh, hs.check(yh), hs != yh]

wh = WordHash.new("x")
def wh.==(o) = false
def wh.!=(o) = :word_ne
p [wh.check(sh), wh != sh, wh.dup.check(sh)]

# Non-Integer Range subclasses (no singletons and singleton overrides).
class StrSpanOnly < Range
  def check(o) = self != o
end
class SubStrSpanOnly < StrSpanOnly
  def !=(o) = :sub_str_ne
end
ss = SubStrSpanOnly.new("a", "c")
p [ss.check("a".."c"), ss != ("a".."c")]

class StrSpan < Range
  def check(o) = self != o
end
rs = StrSpan.new("a", "c")
def rs.==(o) = false
def rs.!=(o) = :sg_str_ne
p [rs.check("a".."c"), rs.dup.check("a".."c"), rs != ("a".."c"), rs.dup != ("a".."c")]

class FltSpan < Range
  def check(o) = self != o
end
rf = FltSpan.new(1.0, 2.0)
def rf.==(o) = false
def rf.!=(o) = :sg_flt_ne
p [rf.check(1.0..2.0), rf.dup.check(1.0..2.0), rf != (1.0..2.0), rf.dup != (1.0..2.0)]

class TmSpan < Range
  def check(o) = self != o
end
t1 = Time.new(2000)
t2 = Time.new(2001)
rt = TmSpan.new(t1, t2)
def rt.==(o) = false
def rt.!=(o) = :sg_tm_ne
p [rt.check(t1..t2), rt.dup.check(t1..t2), rt != (t1..t2), rt.dup != (t1..t2)]

class Pt
  include Comparable
  attr_reader :n
  def initialize(n)
    @n = n
  end
  def <=>(o) = @n <=> o.n
  def succ = Pt.new(@n + 1)
end
class ObjSpan < Range
  def check(o) = self != o
end
p1 = Pt.new(1)
p3 = Pt.new(3)
ro = ObjSpan.new(p1, p3)
def ro.==(o) = false
def ro.!=(o) = :sg_obj_ne
p [ro.check(p1..p3), ro.dup.check(p1..p3), ro != (p1..p3), ro.dup != (p1..p3)]
