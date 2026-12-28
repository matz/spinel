# spinel: not-cruby -- CRuby runs the hooks below; spinel raises NotImplementedError where it cannot, the .expected is authored
# A module's own append_features in a block of Class.new. The hook is left unrun there, so Spinel lets the mixin
# go on only where the hook would just mix the module in: a plain super that surely runs and reaches Module's own
# append_features. Else the include raises NotImplementedError.

# a bare return: CRuby mixes nothing in
module Ret
  def self.append_features(base); return; end
  def f = :f
end
begin
  C1 = Class.new { include Ret }
rescue NotImplementedError => e
  puts e.message
end

# an empty body: CRuby mixes nothing in
module Empty
  def self.append_features(base); end
  def f = :f
end
begin
  C0 = Class.new { include Empty }
rescue NotImplementedError => e
  puts e.message
end

# the super reaches a program's own append_features, through an extend
$log = []
module Parent
  def append_features(base); $log << :parent; super; end
end
module Ext
  extend Parent
  def self.append_features(base) = (super rescue nil)
  def f = :f
end
begin
  C2 = Class.new { include Ext }
rescue NotImplementedError => e
  puts e.message
end

# an optional default that runs code at the call
module Dflt
  def self.append_features(base, extra = ($log << :default)); super(base) rescue nil; end
  def f = :f
end
begin
  C3 = Class.new { include Dflt }
rescue NotImplementedError => e
  puts e.message
end
p $log

# a plain super, a super under rescue, literal defaults, `return super`, a return after the super: the mixin goes on
module Pa
  def self.append_features(base) = super
  def a = :a
end
module Pb
  def self.append_features(base); super rescue nil; end
  def b = :b
end
module Pc
  def self.append_features(base, x = nil); super(base); end
  def c = :c
end
module Pd
  def self.append_features(base, opts = {}, strict: false); return super(base); end
  def d = :d
end
module Pe
  def self.append_features(base); super; return; end
  def e = :e
end
K = Class.new { include Pa; include Pb; include Pc; include Pd; include Pe }
p [K.new.a, K.new.b, K.new.c, K.new.d, K.new.e]

# a super into an extended module's own hook that only passes it on (Matz), a proc default passed as the block
# (Matz), the optional parameter that takes the class, a Rational or Complex default, `return super rescue nil`,
# and a return after the super in a begin or parentheses: the mixin goes on
module Fwd
  def append_features(base) = super
end
module Qa
  extend Fwd
  def self.append_features(base) = super
  def qa = :qa
end
module Qb
  def self.append_features(base, b = proc { 1 }) = super(base, &b)
  def qb = :qb
end
module Qc
  def self.append_features(base = ($log << :never)); super(base); end
  def qc = :qc
end
module Qd
  def self.append_features(base, x = 1r, y: 2i); super(base); end
  def qd = :qd
end
module Qe
  def self.append_features(base); return super rescue nil; end
  def qe = :qe
end
module Qf
  def self.append_features(base); begin; super(base); return; end; end
  def qf = :qf
end
module Qg
  def self.append_features(base); (super(base); return); end
  def qg = :qg
end
L = Class.new { include Qa; include Qb; include Qc; include Qd; include Qe; include Qf; include Qg }
p [L.new.qa, L.new.qb, L.new.qc, L.new.qd, L.new.qe, L.new.qf, L.new.qg], $log

# a bare super with an optional or keyword parameter: CRuby raises ArgumentError at the include
module Bo
  def self.append_features(base, x = nil) = super
  def f = :f
end
begin
  C4 = Class.new { include Bo }
rescue NotImplementedError => e
  puts e.message
end
module Bk
  def self.append_features(base, strict: false) = super
  def f = :f
end
begin
  C5 = Class.new { include Bk }
rescue NotImplementedError => e
  puts e.message
end

# a post parameter that takes the class, a module's own lambda for the default, and a super only in a rescue: the
# hook may not do what Module's does, so the include raises
module Po
  def self.append_features(x = 1, base) = super
  def f = :f
end
module Ol
  def self.lambda(&b) = ($log << :l; b)
  def self.append_features(base, x = lambda { 1 }); super(base); end
  def f = :f
end
module Rs
  def self.append_features(base); nil rescue super; end
  def f = :f
end
begin
  C6 = Class.new { include Po }
rescue NotImplementedError => e
  puts e.message
end
begin
  C7 = Class.new { include Ol }
rescue NotImplementedError => e
  puts e.message
end
begin
  C8 = Class.new { include Rs }
rescue NotImplementedError => e
  puts e.message
end

# a forwarder whose own parameter has another name, `(...)` with `super`, and `return (super(base))`: the mixin goes
# on. A forwarder that passes its second parameter on (nil) raises.
module Fwd2
  def append_features(target) = super(target)
end
module Ra
  extend Fwd2
  def self.append_features(base) = super(base)
  def ra = :ra
end
module Rb
  def self.append_features(...) = super
  def rb = :rb
end
module Rc
  def self.append_features(base); return ((super(base))); end
  def rc = :rc
end
M2 = Class.new { include Ra; include Rb; include Rc }
p [M2.new.ra, M2.new.rb, M2.new.rc]
module FwdNil
  def append_features(target, base = nil) = super(base)
end
module Rn
  extend FwdNil
  def self.append_features(base) = super(base)
  def f = :f
end
begin
  C9 = Class.new { include Rn }
rescue NotImplementedError => e
  puts e.message
end
# A super of an empty rest passes no class: CRuby raises ArgumentError, which the hook rescues
module Sr
  def self.append_features(base, *a)
    begin
      super(*a)
    rescue ArgumentError
      $log << :argerr
    end
  end
end
begin
  C10 = Class.new { include Sr }
rescue NotImplementedError => e
  puts e.message
end
# A later def of the hook that may have run
module Cd
  def self.append_features(b) = (super rescue nil)
end
module Cd
  def self.append_features(b) = (puts "hook"; super)
end if Time.now.year > 0
begin
  C11 = Class.new { include Cd }
rescue NotImplementedError => e
  puts e.message
end
# A frozen class: Module's hook raises FrozenError
module Fz
  def self.append_features(b)
    begin
      super
    rescue FrozenError
      puts "frozen"
    end
  end
end
begin
  C12 = Class.new { freeze; include Fz }
rescue NotImplementedError => e
  puts e.message
end
# In a class body, a hook with a statement that does nothing beside its super mixes the module in
module Nx
  def self.append_features(base, opt = nil)
    x = 1
    [base]
    super(base)
  end
  def nx = :nx
end
module Nt
  def self.append_features(base, opt = nil) = super(base).tap {}
  def nt = :nt
end
class C13; include Nx; include Nt; end
p [C13.new.nx, C13.new.nt]
