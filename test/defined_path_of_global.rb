# defined? of a constant read through a global variable or parentheses
module Pv; module Hid; A = 1; end; private_constant :Hid; end
module DM; A = 1; module In; B = 2; end; end
def t(name)
  puts "#{name}: #{yield.inspect}"
end
t("found") { $dm = DM; defined?($dm::A) }
t("not found") { $dm = DM; defined?($dm::B) }
t("never set") { defined?($nope::B) }
t("not a module") { $n = 3; [defined?($n::A), $n] }
t("changes") { [DM, DM::In, nil, 3].map { |m| $m = m; [defined?($m::A), defined?($m::B)] } }
t("deeper") { $dm = DM; [defined?($dm::In::B), defined?($dm::In::Z), defined?($dm::Out::B)] }
t("deeper of nil") { $dm = nil; defined?($dm::In::B) }
t("builtin") { $f = Float; [defined?($f::EPSILON), defined?($f::NOPE)] }
t("parentheses") { [defined?((DM)::A), defined?((DM)::Z), defined?((DM::In)::B)] }
t("variable in parentheses") { m = DM; [defined?((m)::A), defined?((m)::Z)] }
t("condition") { $dm = DM; defined?($dm::A) ? $dm::A : 0 }
t("later") { $dm = DM; before = defined?($dm::LATE); DM.const_set(:LATE, 1); before }
# ...a call in parentheses, and a module whose definition may not have run
class Pk; def pick = DM; def bad = raise("no"); end
unless ARGV.empty?
  module Never; A = 1; end
  class NeverC; A = 1; end
end
if ARGV.empty?
  module Maybe; A = 1; module Deep; Z = 1; end; end
end
t("call") { $g = Pk.new; defined?(($g.pick)::A) }
t("call raises") { $g = Pk.new; defined?(($g.bad)::A) }
t("call raises plain") { $g = Pk.new; defined?($g.bad::A) }
t("call nested") { $g = Pk.new; [defined?((($g.pick))::A), defined?((($g.bad))::A)] }
t("local call") { g = Pk.new; [defined?((g.pick)::A), defined?((g.bad)::A)] }
t("never") { defined?((Never)::A) }
t("never class") { defined?((NeverC)::A) }
t("maybe") { defined?((Maybe)::A) }
t("maybe not") { defined?((Maybe)::Q) }
t("maybe deep") { defined?((Maybe::Deep)::Z) }
t("never deep") { defined?((Never::Deep)::Z) }
t("missing") { defined?((Nowhere)::A) }
# ...the same behind parentheses, with a private name, and with a call that raises
t("nested") { $dm = DM; [defined?(($dm)::In::B), defined?(($dm)::Out::B), defined?(($dm)::In::Q)] }
t("nested const") { [defined?((DM)::In::B), defined?((DM)::Out::B), defined?((DM)::In::Q)] }
t("private") { defined?((Pv::Hid)::A) }
t("private plain") { defined?(Pv::Hid::A) }
t("private last") { defined?((Pv)::Hid) }
t("double") { defined?(((DM))::A) }
t("local nested") { m = DM; [defined?((m)::In::B), defined?((m)::Out::B)] }
t("middle") { defined?(((DM)::In)::B) }
$boom = true
def k = (raise "x" if $boom; DM)
class Kk; def k = (raise "x" if $boom; DM); end
t("call may raise") { [defined?((k)::A), defined?((k)::In::B), defined?((Kk.new.k)::A)] }
t("call does not") { $boom = false; r = [defined?((k)::A), defined?((k)::In::B), defined?((k)::No::B)]; $kk = Kk.new; r << defined?(($kk.k)::A) }
t("gvar call raises") { $boom = true; $kk = Kk.new; defined?(($kk.k)::A) }
t("not run") { defined?((Pv)::Nope::A) }
class Iv; def initialize = @m = DM; def ask = [defined?(@m::In::B), defined?(@m::Out::B)]; end
t("instance variable nested") { Iv.new.ask }
unless ARGV.empty?
  module TopNever; end
end
if ARGV.empty?
  module TopMaybe; end
end
t("Object") { $m = Object; [defined?($m::TopNever), defined?($m::TopMaybe), defined?($m::DM)] }
t("Object, local") { m = Object; [defined?(m::TopNever), defined?(m::TopMaybe)] }
