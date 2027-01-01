# A prepended module's instance_eval that hands its block on by a bare super,
# on a builtin class beside a class with its own instance_eval.
class Own; def instance_eval; yield :own; end; end
module W; def instance_eval; super; end; end
class Integer; prepend W; end
[Own.new, false, 3, "s"].each { |x| p x.instance_eval { |v| v.is_a?(Own) ? :self : v } }
p 3.instance_eval { |v| v + 1 }
p [3, "s"].first.instance_eval { |v| v }
p Own.new.instance_eval { |v| v }

# A method that only hands the call on, in each way it can be written.
module Named
  def instance_eval(&b) = super(&b)
  def instance_exec(*a, &b) = super(*a, &b)
end
module Rest
  def instance_eval(*, &) = super(*, &)
  def instance_exec(x, &b) = super(x, &b)
end
class Float; prepend Named; end
class Symbol; prepend Rest; end
p 2.5.instance_eval { |v| [self, v] }
p 2.5.instance_exec(1) { |v| [self, v] }
p :q.instance_eval { |v| [self, v] }
p :q.instance_exec(1) { |v| [self, v] }

# Two modules that only hand the call on, one over the other.
module Inner
  def instance_eval; super; end
end
module Outer
  def instance_eval; super; end
end
class Range; prepend Inner; prepend Outer; end
class Complex; prepend Inner; prepend Outer; end
p (1..2).instance_eval { |v| [self, v] }
p Complex(1, 2).instance_eval { |v| [self, v] }
