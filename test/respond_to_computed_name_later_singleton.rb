# respond_to? of a name computed at run time, before and after a def gives the object a singleton method
class C; def base = 0; end
OBJ = C.new
def n(x) = [x][0]
def r = OBJ.respond_to?(n(:s))
def sd = (OBJ.send(n(:s)) rescue :none)
def ps = (OBJ.public_send(n(:s)) rescue :none)
def me = (OBJ.method(n(:s)).call rescue :none)
def sm = OBJ.singleton_methods
def ms = OBJ.methods(false)
def mi = OBJ.methods.include?(n(:s))
def pm = OBJ.public_methods(false).include?(n(:s))
def sc = OBJ.singleton_class.method_defined?(:s)
def box = [OBJ, 3][0].respond_to?(n(:s))
def boxl = [OBJ, 3][0].respond_to?(:s)
def go = p(r, sd, ps, me, sm, ms, mi, pm, sc, box, boxl)
go
def OBJ.s = 1
go
p C.new.respond_to?(n(:s)), OBJ.respond_to?(n(:base)), OBJ.class
x = C.new
held = [x, 3]
p held[0].respond_to?(n(:late))
def x.late = 2
p held[0].respond_to?(n(:late)), x.respond_to?(n(:late)), x.respond_to?(n(:base))
pl = Object.new
hp = [pl, "s"]
p pl.respond_to?(n(:one)), hp[0].respond_to?(n(:one))
def pl.one = 1
p pl.respond_to?(n(:one)), hp[0].respond_to?(n(:one)), hp[1].respond_to?(n(:one)), Object.new.respond_to?(n(:one))
lam = -> { pl.respond_to?(n(:more)) }
p lam.call
def pl.more = 2
p lam.call, pl.respond_to?(n(:more), true)
NIL_OR = [nil, C.new]
p NIL_OR.map { |v| v.respond_to?(n(:base)) }
class Arr < Array; end
arr = Arr.new
p arr.respond_to?(n(:push)), arr.respond_to?(n(:s))
p C.respond_to?(n(:new)), C.respond_to?(n(:s))
class Co; def hi = 0; end
CO = Co.new
def cq = %i[hi a b to_s nope].map { |x| CO.respond_to?(x) }
p cq
def CO.a = 1
p cq
def CO.hi = 2
def CO.to_s = "co"
p cq
def CO.b = 3
p cq, Co.new.respond_to?([:a][0])
