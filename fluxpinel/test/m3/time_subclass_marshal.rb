# Marshal of subclasses of Time with marshal_dump and marshal_load
def t(n); r = yield; puts "#{n}: #{r.inspect}"; rescue StandardError => e; puts "#{n}: #{e.class}: #{e.message.sub(/0x\h+/, '')}"; end
def rt(x) = Marshal.load(Marshal.dump(x))
def b(x) = Marshal.dump(x).bytes.size
class A < Time; attr_accessor :v; def marshal_dump = [to_i, @v]; def marshal_load(a); initialize; @v = a; end; end
t("class arr") { a = A.at(5); a.v = "iv"; x = rt(a); [x.class, x.v, Marshal.dump(a)] }
class P < Time; def marshal_dump = {t: to_i}; def marshal_load(h); @h = h; end; attr_reader :h; end
class Q < P; end
t("parent hash") { x = rt(Q.at(7)); [x.class, x.h] }
module M; def marshal_dump = "m#{to_i}"; def marshal_load(s); @s = s; end; attr_reader :s; end
class R < Time; include M; end
t("module") { x = rt(R.at(8)); [x.class, x.s, Marshal.dump(R.at(8))] }
t("uninit after load") { rt(Q.at(7)).to_i }
t("shared") { a = A.at(5); x = rt([a, a, "s", a]); [x[0].equal?(x[1]), x[0].equal?(x[3]), Marshal.dump([a, a])] }
t("after") { s = +"str"; a = A.at(1); x = rt([a, s, a, s]); [x[1], x[3].equal?(x[1]), x[2].equal?(x[0])] }
t("in hash") { a = R.at(3); x = rt({k: a, j: a}); [x[:k].equal?(x[:j]), x[:k].s] }
class Rec < Time; attr_accessor :me; def marshal_dump = [self.me]; def marshal_load(a); @me = a[0]; end; end
t("recursive via data") { a = Rec.at(1); a.me = [a]; Marshal.dump(a) }
class Same < Time; def marshal_dump = self.class.at(0); def marshal_load(a); end; end
t("same class") { Marshal.dump(Same.at(1)) }
class Self < Time; def marshal_dump = [self]; def marshal_load(a); @a = a; end; attr_reader :a; end
t("self in data") { x = rt(Self.at(1)); x.a[0].equal?(x) }
class NoLoad < Time; def marshal_dump = 1; end
t("no load") { rt(NoLoad.at(1)) }
class NoDump < Time; def marshal_load(a); end; end
t("load only") { x = rt(NoDump.at(1)); [x.class, x.to_i] }
class Both < Time; def marshal_dump = 2; def marshal_load(a); @a = a; end; def _dump(l) = "no"; def self._load(s) = now; attr_reader :a; end
t("both") { rt(Both.at(1)).a }
class SS < String; def marshal_dump = [to_s]; def marshal_load(a); replace("L#{a[0]}"); end; end
class AA < Array; def marshal_dump = {n: size}; def marshal_load(h); push(h); end; end
class HH < Hash; def marshal_dump = [size]; def marshal_load(a); self[:n] = a; end; end
t("str arr hash") { [rt(SS.new("q")), rt(AA.new([1])), rt(HH.new), Marshal.dump(SS.new("q"))] }
t("plain") { a = A.superclass.at(5); x = rt([a, a]); [x[0].to_i, x[0].equal?(x[1])] }
class PlainSub < Time; attr_accessor :tag; end
t("plain sub") { a = PlainSub.at(5); a.tag = 1; x = rt([a, a, "z"]); [x[0].class, x[0].tag, x[0].equal?(x[1]), x[2]] }
