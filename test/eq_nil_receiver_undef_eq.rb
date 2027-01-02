# spinel: share
# nil in a typed variable whose class undefines == (in its first body or a
# later reopening) still compares as nil via ==, !=, and ===, while a live
# instance raises NoMethodError.

class UStr < String; undef_method :==; end
class UAry < Array; undef_method :==; end
class UHsh < Hash; undef_method :==; end
class UStc < Struct.new(:v); undef_method :==; end
class UDat < Data.define(:v); undef_method :==; end
class UExc < StandardError; undef_method :==; end
class UPln; undef_method :==; end

class LStc < Struct.new(:v); end
class LDat < Data.define(:v); end
class LExc < StandardError; end
class LPln; def ==(o) = false; end

def try_it
  yield
rescue NoMethodError => e
  e.message
end

s = ARGV.empty? ? nil : UStr.new("a")
a = ARGV.empty? ? nil : UAry.new([1])
h = ARGV.empty? ? nil : UHsh.new
r = ARGV.empty? ? nil : UStc.new(1)
d = ARGV.empty? ? nil : UDat.new(v: 1)
e = ARGV.empty? ? nil : UExc.new("a")
q = ARGV.empty? ? nil : UPln.new

p [s == nil, s != nil, s === nil, s == 5, s != 5]
p [a == nil, a != nil, a === nil, a == 5, a != 5]
p [h == nil, h != nil, h === nil, h == 5, h != 5]
p [r == nil, r != nil, r === nil, r == 5, r != 5]
p [d == nil, d != nil, d === nil, d == 5, d != 5]
p [e == nil, e != nil, e === nil, e == 5, e != 5]
p [q == nil, q != nil, q === nil, q == 5, q != 5]

p try_it { UStr.new("a") == nil }
p try_it { UStc.new(1) == nil }
p try_it { UDat.new(v: 1) == nil }
p try_it { UExc.new("a") == nil }
p try_it { UPln.new == nil }

lr = ARGV.empty? ? nil : LStc.new(1)
ld = ARGV.empty? ? nil : LDat.new(v: 1)
le = ARGV.empty? ? nil : LExc.new("a")
lq = ARGV.empty? ? nil : LPln.new
p [lr == nil, ld == nil, le == nil, lq == nil]

class LStc; undef_method :==; end
class LDat; undef_method :==; end
class LExc; undef_method :==; end
class LPln; undef_method :==; end

def eq_nil(x) = x == nil
p [lr == nil, lr != nil, lr === nil, lr == 5, eq_nil(lr)]
p [ld == nil, ld != nil, ld === nil, ld == 5, eq_nil(ld)]
p [le == nil, le != nil, le === nil, le == 5, eq_nil(le)]
p [lq == nil, lq != nil, lq === nil, lq == 5, eq_nil(lq)]
p [try_it { LStc.new(1) == nil }, try_it { LDat.new(v: 1) == nil }, try_it { LExc.new("a") == nil }, try_it { LPln.new == nil }]
