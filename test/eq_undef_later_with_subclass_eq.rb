# spinel: share
# Undefining == later on a parent class whose subclass defines == must not
# raise early, break C compilation, or invert != on the subclass.

class PStc < Struct.new(:v); end
class CStc < PStc
  def ==(o) = false
end

class PDat < Data.define(:v); end
class CDat < PDat
  def ==(o) = false
end

class PAry < Array; end
class CAry < PAry
  def ==(o) = false
end

class PHsh < Hash; end
class CHsh < PHsh
  def ==(o) = false
end

class PStr < String; end
class CStr < PStr
  def ==(o) = false
end

class PPln; end
class CPln < PPln
  def ==(o) = false
end

def try_it
  yield
rescue NoMethodError => e
  e.message
end

def probe_all(tag)
  ps = PStc.new(1); cs = CStc.new(1)
  pd = PDat.new(v: 1); cd = CDat.new(v: 1)
  pa = PAry.new([1]); ca = CAry.new([1])
  ph = PHsh.new; ch = CHsh.new
  pt = PStr.new("a"); ct = CStr.new("a")
  pp = PPln.new; cp = CPln.new
  puts "#{tag} stc: #{[try_it { ps == PStc.new(1) }, try_it { ps != PStc.new(1) }, try_it { ps === PStc.new(1) }, try_it { [ps, 1][0] == PStc.new(1) }, cs == cs, cs != cs].inspect}"
  puts "#{tag} dat: #{[try_it { pd == PDat.new(v: 1) }, try_it { pd != PDat.new(v: 1) }, try_it { [pd, 1][0] == PDat.new(v: 1) }, cd == cd, cd != cd].inspect}"
  puts "#{tag} ary: #{[try_it { pa == PAry.new([1]) }, try_it { pa != PAry.new([1]) }, try_it { [pa, 1][0] == PAry.new([1]) }, ca == ca, ca != ca].inspect}"
  puts "#{tag} hsh: #{[try_it { ph == PHsh.new }, try_it { ph != PHsh.new }, try_it { [ph, 1][0] == PHsh.new }, ch == ch, ch != ch].inspect}"
  puts "#{tag} str: #{[try_it { pt == PStr.new("a") }, try_it { pt != PStr.new("a") }, try_it { [pt, 1][0] == PStr.new("a") }, ct == ct, ct != ct].inspect}"
  puts "#{tag} pln: #{[try_it { pp == pp }, try_it { pp != pp }, try_it { [pp, 1][0] == pp }, cp == cp, cp != cp].inspect}"
end

ps0 = PStc.new(1); cs0 = CStc.new(1)
p [ps0 == PStc.new(1), ps0 != PStc.new(1), ps0 == PStc.new(1) ? :y : :n, cs0 != cs0]
probe_all("before")

class PStc; undef_method :==; end
class PDat; undef_method :==; end
class PAry; undef_method :==; end
class PHsh; undef_method :==; end
class PStr; undef_method :==; end
class PPln; undef_method :==; end

probe_all("after")
p [try_it { ps0 == PStc.new(1) }, try_it { ps0 != PStc.new(1) }, cs0 == cs0, cs0 != cs0]
