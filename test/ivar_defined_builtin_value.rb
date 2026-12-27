# A builtin predicate validates names and dispatches to a program's override.
class Time; def instance_variable_defined?(n) = 77; end
p 1r.instance_variable_defined?(:@a), proc {}.instance_variable_defined?(:@a)
p method(:p).instance_variable_defined?(:@a), $stdout.instance_variable_defined?(:@a)
p(1r.instance_variable_defined?(:@a) ? 1 : 2)
p Time.at(0).instance_variable_defined?(:@a)
p((1r.instance_variable_defined?("@") rescue $!.class))
p((proc {}.instance_variable_defined?(:@@a) rescue $!.class))
p(($stdout.instance_variable_defined?("@1") rescue $!.message))
def ivar_name(n)
  puts :name
  n
end

p 1r.instance_variable_defined?(ivar_name(:@a))

pr = proc { 42 }
boxed = [pr, 1].first
boxed.instance_variable_set(:@a, nil)
p pr.instance_variable_defined?(:@a)
p pr.instance_variable_defined?(ivar_name(:@a))
