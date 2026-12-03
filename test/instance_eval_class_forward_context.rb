# Regression tests for:
# 1. Sibling class forwards joining different class targets as dynamic Class
# 2. Stopping class-context propagation at object-forwarding blocks while
#    preserving it across ordinary blocks
# 3. Top-level self-reading method called via dynamic class-value instance_eval

# 1. Sibling class forwards to distinct classes
class FwdA
  def self.tag = :a
end

class FwdB
  def self.tag = :b
end

class FwdRunner
  def self.pick(flag, &b)
    if flag
      FwdA.instance_eval(&b)
    else
      FwdB.instance_eval(&b)
    end
  end
end

p [:f1_direct, FwdRunner.pick(true) { self.tag }, FwdRunner.pick(false) { self.tag }]
p [:f1_nested, FwdRunner.pick(true) { self.instance_eval { self.tag } }, FwdRunner.pick(false) { self.instance_eval { self.tag } }]

# 2. Class-context propagation stops at resolved object/class forwarding blocks
class CtxInner
  def configure(&b)
    instance_eval(&b)
  end

  def tag = :inner_obj

  def self.cls_cfg(&b)
    instance_eval(&b)
  end

  def self.who = :inner_cls
end

class CtxOuter
  def self.who = :outer_cls
end

p [:f2_obj, CtxOuter.instance_eval {
  [self.class, [1].map { self.who }, CtxInner.new.configure { [self.class, tag] }]
}]

p [:f2_proc_and_cls, CtxOuter.instance_eval {
  pr = proc { self.class }
  [self.who, CtxInner.new.configure(&pr), CtxInner.cls_cfg { self.instance_eval { self.who } }]
}]

# 3. Top-level self-reading def invoked from dynamic class-value instance_eval
def ie_identity = self

class IdOwn
  def self.ie_identity = :own
end

class IdFallback; end

[true, false].each do |flag|
  recv = flag ? IdOwn : IdFallback
  p [:f3_dyn, recv.instance_eval { ie_identity }]
end
p [:f3_static, IdFallback.instance_eval { ie_identity }]
p [:f3_main, ie_identity]

[true, false].each do |flag|
  recv = flag ? IdOwn : IdFallback
  begin
    p [:f3_expl, recv.ie_identity]
  rescue NoMethodError
    p [:f3_expl_priv]
  end
end

# 4. Top-level def writing a top-level ivar called inside a block alongside
#    instance_eval must stay a Toplevel method (not promoted into Object).
def save_top_ivar(v, &b)
  @saved_top = b
  yield v
end

out = []
2.times { |i| out << save_top_ivar(i) { |n| n * 10 } }
p [:f4_top_ivar, out, @saved_top.call(7)]
