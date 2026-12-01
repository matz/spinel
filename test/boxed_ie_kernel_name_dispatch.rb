# Receiverless calls to Kernel method names (such as `format`) inside
# `instance_eval` / `instance_exec` on a boxed receiver must:
# 1. Not resolve against an enclosing lexical class that defines that name when
#    the boxed receiver is not an instance of that class (e.g. nil, Integer, or
#    another class).
# 2. Dispatch to the receiver's own method when the boxed receiver's runtime
#    class overrides that Kernel name, and fall back to Kernel otherwise.

class Outer
  def format(*a) = 42

  def eval_nil_or_int
    v = [nil, 1].first
    v.instance_eval { format("%s", "ok") }
  end

  def eval_any(v)
    v.instance_eval { format("%s", "ok") }
  end

  def exec_any(v, arg)
    v.instance_exec(arg) { |x| format("%s:%s", "ok", x) }
  end
end

class Inner
  def format(*a) = "inner:#{a.join(",")}"
end

class Other
  def tag = :other
end

o = Outer.new
p [:outer_nil, o.eval_nil_or_int]

[nil, 1, Outer.new, Inner.new, Other.new].each do |v|
  p [:eval, v.class, o.eval_any(v)]
end

[nil, Outer.new, Inner.new, Other.new].each do |v|
  p [:exec, v.class, o.exec_any(v, "z")]
end

# Top-level boxed receiver with Inner#format vs nil
v1 = [Inner.new, nil].first
v2 = [Inner.new, nil].last
p [:top_inner, v1.instance_eval { format("%s", "ok") }]
p [:top_nil, v2.instance_eval { format("%s", "ok") }]
