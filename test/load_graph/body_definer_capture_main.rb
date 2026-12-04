# Method / UnboundMethod capture on methods defined inside method bodies
# (`def`, `define_method`, `define_singleton_method`, `attr_*`) checks the
# version cell at capture time, raising NameError until the defining body runs.

class BodyDefHost
  def self.setup
    def m(x) = x + 1
  end
end

class BodyDefSub < BodyDefHost; end

class BodyDmHost
  def self.setup
    define_method(:dm) { |x| x * 3 }
  end
  def self.setup_cside
    define_singleton_method(:cm) { |x| x * 2 }
  end
end

class BodyOverrideHost
  def m(x) = [:old, x]
  def self.setup
    define_method(:m) { |x| [:new, x] }
  end
end

class BodyAttrHost
  def initialize(x) = @x = x
  def self.setup
    attr_accessor :x
  end
end

class BodyCondHost
  def self.maybe(flag)
    define_method(:ping) { :pong } if flag
  end
end

def grab_dm(k) = k.method(:dm)

# Body def: dropped and used Method / UnboundMethod before and after setup
bd = BodyDefHost.new
bds = BodyDefSub.new
begin; bd.method(:m); rescue NameError => e; p [:bd_m_drop, e.class, e.message]; end
begin; BodyDefHost.instance_method(:m); rescue NameError => e; p [:bd_u_drop, e.class, e.message]; end
u0 = nil
begin; u0 = BodyDefHost.instance_method(:m); rescue NameError => e; p [:bd_u_used, e.class, e.message]; end
p [:bad, u0.bind_call(bd, 1)] if u0
begin; bds.method(:m); rescue NameError => e; p [:bds_m_before, e.class, e.message]; end
begin; BodyDefSub.instance_method(:m); rescue NameError => e; p [:bds_u_before, e.class, e.message]; end
BodyDefHost.setup
m_bd = bd.method(:m)
u_bd = BodyDefHost.instance_method(:m)
p [:bd_after, m_bd.name, m_bd.owner, m_bd.arity, m_bd.call(10), u_bd.bind_call(bd, 20), u_bd.bind(bd).call(30),
   bds.method(:m).call(5), BodyDefSub.instance_method(:m).bind_call(bds, 6)]

# Body define_method + define_singleton_method: instance, helper, UnboundMethod, public_method, send
begin; BodyDmHost.instance_method(:dm); rescue NameError => e; p [:dm_u_before_new, e.class, e.message]; end
dmh = BodyDmHost.new
begin; dmh.method(:dm); rescue NameError => e; p [:dm_m_before, e.class]; end
begin; dmh.public_method(:dm); rescue NameError => e; p [:dm_pm_before, e.class]; end
begin; grab_dm(dmh); rescue NameError => e; p [:dm_helper_before, e.class]; end
begin; dmh.send(:method, :dm); rescue NameError => e; p [:dm_send_before, e.class]; end
begin; BodyDmHost.method(:cm); rescue NameError => e; p [:cm_before, e.class]; end
begin; BodyDmHost.public_method(:cm); rescue NameError => e; p [:cm_pm_before, e.class]; end
BodyDmHost.setup
BodyDmHost.setup_cside
m_dm = dmh.method(:dm)
u_dm = BodyDmHost.instance_method(:dm)
p [:dm_after, m_dm.name, m_dm.owner, m_dm.call(4), m_dm.to_proc.call(5),
   dmh.public_method(:dm).call(6), grab_dm(dmh).call(7), dmh.send(:method, :dm).call(8),
   u_dm.bind_call(dmh, 9), u_dm.bind(dmh).call(10)]
p [:cm_after, BodyDmHost.method(:cm).call(3), BodyDmHost.public_method(:cm).call(4)]

# Override existing def via body define_method: captures snapshot the live version
ov = BodyOverrideHost.new
om1 = ov.method(:m)
ou1 = BodyOverrideHost.instance_method(:m)
BodyOverrideHost.setup
om2 = ov.method(:m)
ou2 = BodyOverrideHost.instance_method(:m)
p [:ov, om1.call(1), om2.call(2), ou1.bind_call(ov, 3), ou2.bind_call(ov, 4)]

# Body attr_accessor reader & writer capture
ah = BodyAttrHost.new(10)
begin; ah.method(:x); rescue NameError => e; p [:attr_r_before, e.class]; end
begin; BodyAttrHost.instance_method(:x=); rescue NameError => e; p [:attr_w_before, e.class]; end
BodyAttrHost.setup
mr = ah.method(:x)
uw = BodyAttrHost.instance_method(:x=)
p [:attr_r1, mr.call]
uw.bind_call(ah, 99)
p [:attr_r2, mr.call]

# Conditional body define_method capture
ch = BodyCondHost.new
BodyCondHost.maybe(false)
begin; ch.method(:ping); rescue NameError => e; p [:cond_false, e.class]; end
BodyCondHost.maybe(true)
p [:cond_true, ch.method(:ping).call]
