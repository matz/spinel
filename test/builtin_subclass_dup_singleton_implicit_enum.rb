# spinel: share
# Implicitly called optional-parameter overrides (p, "#{...}", case/in, &obj,
# case/when), compiler-synthesized helpers (__enum_*, Hash#[] over default,
# boxed block-taking overrides), and nil-returning hash/to_i/to_f overrides
# all work on builtin subclasses and their dups.
class ImpWord < String; end
iw = ImpWord.new("abc")
def iw.inspect(depth = 0) = "#<ImpWord>"
p iw
p iw.dup

class BoolDefWord < String; end
bw = BoolDefWord.new("xyz")
def bw.inspect(verbose = false) = "#<BoolDefWord>"
p bw
p bw.dup

class ImpList < Array; end
il = ImpList.new([1, 2])
def il.to_s(x = 0) = "SG_LIST"
def il.deconstruct(x = 0) = [9, 8]
p ["#{il}", "#{il.dup}"]
p(case il.dup; in [a, b]; [a, b]; end)

class ImpHash < Hash; end
ih = ImpHash.new
ih[:a] = 10
def ih.to_proc(x = 0) = ->(k) { 99 }
p [[:a].map(&ih), [:a].map(&ih.dup)]

class ImpSpan < Range; end
ir = ImpSpan.new(1, 5)
def ir.===(o, x = 0) = false
p [case 3; when ir; :orig; else :miss; end, case 3; when ir.dup; :dup; else :miss; end]

class EnumList < Array; end
el = EnumList.new([1, 2, 3])
def el.each(&b) = super(&b)
p el.dup.inject(:+)
acc = 0
for v in el.dup
  acc += v
end
p acc

class MapList < Array; end
ml = MapList.new([1, 2, 3])
def ml.map(&b) = super(&b)
qm = [ml.dup, 3].first
p qm.map { |x| x + 1 }

class EnumSpan < Range; end
er = EnumSpan.new(1, 3)
def er.each(&b) = super(&b)
p [er.dup.to_a, [*er.dup]]

class DefHash < Hash; end
dh = DefHash.new(7)
dh[:a] = 1
def dh.default(k = nil) = 42
p [dh[:a], dh[:missing], dh.dup[:a], dh.dup[:missing]]

class DefProcHash < Hash; end
dp = DefProcHash.new { |h, k| "#{k}!" }
dp[:a] = "one"
def dp.default(k = nil) = "sg"
p [dp[:a], dp[:missing], dp.dup[:a], dp.dup[:missing]]

class NilHashList < Array; end
nh = NilHashList.new([1])
def nh.hash = nil
p nh.hash

class NilNumWord < String; end
nn = NilNumWord.new("12")
def nn.to_i = nil
def nn.to_f = nil
p [nn.to_i, nn.to_f]
