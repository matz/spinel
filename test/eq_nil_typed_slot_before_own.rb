# spinel: share
# nil in a typed variable of a core or plain subclass answers by Object#==
# before and after the class defines, aliases, or undefines its own ==.

class ObjStr < String; end
class ObjAry < Array; end
class ObjHsh < Hash; end
class ObjStc < Struct.new(:v); end
class ObjDat < Data.define(:v); end
class ObjExc < StandardError; end
class ObjPln; end

class Object
  def ==(o) = o.equal?(5)
end

s = ARGV.empty? ? nil : ObjStr.new("a")
a = ARGV.empty? ? nil : ObjAry.new([1])
h = ARGV.empty? ? nil : ObjHsh.new
r = ARGV.empty? ? nil : ObjStc.new(1)
d = ARGV.empty? ? nil : ObjDat.new(v: 1)
e = ARGV.empty? ? nil : ObjExc.new("a")
q = ARGV.empty? ? nil : ObjPln.new

def pick_stc(f) = f ? ObjStc.new(1) : nil
def pick_exc(f) = f ? ObjExc.new("a") : nil
class Holder
  attr_accessor :stc, :exc
  def fill
    @stc = ObjStc.new(1)
    @exc = ObjExc.new("a")
  end
end
hd = Holder.new

p [s == 5, s == nil, s != 5, s === 5, s === nil]
p [a == 5, a == nil, a != 5, a === 5, a === nil]
p [h == 5, h == nil, h != 5, h === 5, h === nil]
p [r == 5, r == nil, r != 5, r === 5, r === nil]
p [d == 5, d == nil, d != 5, d === 5, d === nil]
p [e == 5, e == nil, e != 5, e === 5, e === nil]
p [q == 5, q == nil, q != 5, q === 5, q === nil]
p [pick_stc(false) == 5, pick_stc(false) != 5, pick_exc(false) == 5]
p [hd.stc == 5, hd.stc == nil, hd.exc == 5, hd.exc != 5]
p(r == 5 ? :yes : :no, !(r == nil) ? :bang : :nobang)

def run(&b) = b.call
p [run { r == 5 }, run { d == 5 }, run { e == 5 }, run { a == 5 }]

class ObjStr; def ==(o) = false; end
class ObjAry; def ==(o) = super; end
class ObjHsh; def ==(o) = false; end
class ObjStc; def ==(o) = false; end
class ObjDat; def lk(o) = false; alias == lk; end
class ObjExc; undef_method :==; end
class ObjPln; def ==(o) = false; end

p [run { s == 5 }, run { a == 5 }, run { h == 5 }, run { r == 5 }, run { d == 5 }, run { e == 5 }, run { q == 5 }]
p [run { s == nil }, run { r == nil }, run { d == nil }, run { e == nil }]
