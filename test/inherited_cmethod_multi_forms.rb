# Inherited class methods running multi-target define_method (per-class env),
# remove_method, undef_method, visibility words, and alias_method vs lexical
# alias.

# 1. Per-class define_method env (bare and self., 3-level hierarchy & poly dispatch)
class EnvBase
  def self.install(tag)
    define_method(:val) { tag }
  end
  def self.install_self(tag)
    self.define_method(:sval) { tag }
  end
end
class EnvMid < EnvBase; end
class EnvLeaf < EnvMid; end

EnvBase.install(10)
EnvMid.install(20)
EnvBase.install_self(100)
EnvMid.install_self(200)
objs = [EnvBase.new, EnvMid.new, EnvLeaf.new]
p [:env1, EnvBase.new.val, EnvMid.new.val, EnvLeaf.new.val, objs.map { |o| o.val }, EnvBase.new.sval, EnvMid.new.sval]
EnvLeaf.install(30)
EnvBase.install(40)
p [:env2, EnvBase.new.val, EnvMid.new.val, EnvLeaf.new.val, objs.map { |o| o.val }]

# 2. Multi-target remove_method and undef_method (statement & expression forms, inherited undef)
class RmBase
  def m; :base_m; end
  def u; :base_u; end
  def self.drop_m
    remove_method :m
  end
  def self.drop_m_expr(flag)
    flag ? (remove_method(:m); :removed) : :kept
  end
  def self.drop_u
    undef_method :u
  end
end
class RmMid < RmBase
  def m; :mid_m; end
end
class RmLeaf < RmMid
  def m; :leaf_m; end
end

p [:rm0, RmBase.new.m, RmMid.new.m, RmLeaf.new.m]
p [:rm1, RmLeaf.drop_m_expr(true), RmBase.new.m, RmMid.new.m, RmLeaf.new.m]
RmMid.drop_m
p [:rm2, RmBase.new.m, RmMid.new.m, RmLeaf.new.m]
begin
  RmMid.drop_m
rescue NameError => e
  p [:rm_err, e.class.name]
end

RmMid.drop_u
p [:un, RmBase.new.u, (RmMid.new.u rescue $!.class.name), (RmLeaf.new.u rescue $!.class.name)]

# 3. Multi-target visibility words (statement & expression forms, instance & class methods, return value)
class VisBase
  def secret; :base_s; end
  def self.cm; :base_cm; end
  def self.hide_inst
    private :secret
  end
  def self.maybe_hide_inst(flag)
    flag && private(:secret)
  end
  def self.show_inst
    public :secret
  end
  def self.hide_cm
    private_class_method :cm
  end
end
class VisSub < VisBase
  def secret; :sub_s; end
  def self.cm; :sub_cm; end
end

VisSub.maybe_hide_inst(false)
p [:vis0, VisBase.new.secret, VisSub.new.secret, VisBase.cm, VisSub.cm]
VisSub.maybe_hide_inst(true)
p [:vis1, VisBase.new.secret, (VisSub.new.secret rescue $!.class.name)]
VisSub.show_inst
p [:vis2, VisSub.new.secret]
VisSub.hide_inst
p [:vis3, VisBase.new.secret, (VisSub.new.secret rescue $!.class.name)]
p [:vis4, VisSub.hide_cm.name, VisBase.cm, (VisSub.cm rescue $!.class.name)]

# 4. Multi-target alias_method vs lexical keyword alias in inherited class method
class AlBase
  def orig; :base_orig; end
  def self.make_alias
    alias_method :copy, :orig
  end
  def self.make_kw_alias
    alias kw_copy orig
  end
end
class AlSub < AlBase
  def orig; :sub_orig; end
end

AlBase.make_alias
AlSub.make_alias
p [:al, AlBase.new.copy, AlSub.new.copy]
AlSub.make_kw_alias
p [:kw_al, AlBase.new.kw_copy, AlSub.new.kw_copy]

# 5. Intervening ancestor alias target (Base -> Mid -> Leaf)
class AlBase3
  def orig; :base3; end
  def self.install
    alias_method :copied, :orig
  end
end
class AlMid3 < AlBase3
  def orig; :mid3; end
end
class AlLeaf3 < AlMid3; end
AlBase3.install
AlLeaf3.install
p [:al3, AlBase3.new.copied, AlLeaf3.new.copied]

# 6. Explicit self.define_method inside class << self registers on class side
class ScSelfDm
  class << self
    self.define_method(:foo) { 42 }
  end
end
p [:sc_self_dm, ScSelfDm.foo, ScSelfDm.new.respond_to?(:foo)]
