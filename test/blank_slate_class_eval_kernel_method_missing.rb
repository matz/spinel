# A bare Kernel-named call written inside class_eval, module_eval, or an
# included module on a BasicObject subclass dispatches to method_missing.
# A BasicObject subclass that includes Kernel still calls Kernel's method.

module NonClassMod
end

module Mix
  def mix_raise = raise("from_mix")
  def mix_bad_cls = Class.new(NonClassMod)
  module_eval("def mix_eval_raise = raise('from_mix_eval')")
  module_eval("def mix_eval_env_bad = ENV.assoc(:sym)")
  module_eval("def mix_eval_env_ok = ENV.assoc('SPINEL_REVIEW_CONTROL')")
end

class B < BasicObject
  include ::Mix

  def method_missing(m, *a)
    [:mm, m, a]
  end

  def direct = raise("direct")
  def direct_env_bad = ::ENV.assoc(:sym)
  class_eval("def eval_raise = raise('x')")
  class_eval("def eval_puts = puts('y')")
  class_eval("def eval_format = format('%d', 1)")
end

class WithKernel < BasicObject
  include ::Kernel

  def method_missing(m, *a)
    [:mm, m, a]
  end

  class_eval("def eval_bad = raise('real')")
  class_eval("def eval_fmt = format('%d', 3)")
end

ENV.delete("SPINEL_REVIEW_CONTROL")

b = B.new
p [:direct, b.direct]
p [:eval_raise, b.eval_raise]
p [:eval_puts, b.eval_puts]
p [:eval_format, b.eval_format]
p [:mix_raise, b.mix_raise]
p [:mix_bad_cls, (begin; b.mix_bad_cls; rescue ::TypeError => e; e.class; end)]
p [:mix_eval_raise, b.mix_eval_raise]
p [:mix_eval_env_bad, (begin; b.mix_eval_env_bad; rescue ::TypeError => e; e.class; end)]
p [:mix_eval_env_ok, b.mix_eval_env_ok]
p [:direct_env_bad, (begin; b.direct_env_bad; rescue ::TypeError => e; e.class; end)]

wk = WithKernel.new
p [:wk_fmt, wk.eval_fmt]
p [:wk_bad, (begin; wk.eval_bad; rescue ::RuntimeError => e; e.message; end)]
