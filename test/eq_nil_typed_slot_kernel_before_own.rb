# spinel: share
# nil in a typed variable of a core or plain subclass answers by Kernel#==
# (and builds cleanly when Kernel#== is the only reopening), before and after
# the class gets its own ==.

class KrnStr < String; end
class KrnAry < Array; end
class KrnHsh < Hash; end
class KrnStc < Struct.new(:v); end
class KrnDat < Data.define(:v); end
class KrnExc < StandardError; end
class KrnPln; end

module Kernel
  def ==(o) = o.equal?(5)
end

s = ARGV.empty? ? nil : KrnStr.new("a")
a = ARGV.empty? ? nil : KrnAry.new([1])
h = ARGV.empty? ? nil : KrnHsh.new
r = ARGV.empty? ? nil : KrnStc.new(1)
d = ARGV.empty? ? nil : KrnDat.new(v: 1)
e = ARGV.empty? ? nil : KrnExc.new("a")
q = ARGV.empty? ? nil : KrnPln.new

def pick_dat(f) = f ? KrnDat.new(v: 1) : nil
p [s == 5, s == nil, s != 5, s === 5, s === nil]
p [a == 5, a == nil, a != 5]
p [h == 5, h == nil, h != 5]
p [r == 5, r == nil, r != 5, r === 5, r === nil]
p [d == 5, d == nil, d != 5, pick_dat(false) == 5]
p [e == 5, e == nil, e != 5, e === 5, e === nil]
p [q == 5, q == nil, q != 5]

def call_eq(&b) = b.call
p [call_eq { r == 5 }, call_eq { e == 5 }, call_eq { q == 5 }]

class KrnStr; def ==(o) = false; end
class KrnAry; def ==(o) = false; end
class KrnHsh; def ==(o) = false; end
class KrnStc; def ==(o) = false; end
class KrnDat; def ==(o) = false; end
class KrnExc; def ==(o) = false; end
class KrnPln; def ==(o) = false; end

p [call_eq { s == 5 }, call_eq { a == 5 }, call_eq { h == 5 }, call_eq { r == 5 }, call_eq { d == 5 }, call_eq { e == 5 }, call_eq { q == 5 }]
p [call_eq { r == nil }, call_eq { e == nil }, call_eq { r != 5 }]
