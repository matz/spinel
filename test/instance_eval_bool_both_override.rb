# TrueClass and FalseClass both have the method, and yield or answer values of
# different types.
class TrueClass; def instance_eval; yield 1; end; end
class FalseClass; def instance_eval; yield "f"; end; end
b = ARGV.empty?
p(b.instance_eval { |x| x })
p((!b).instance_eval { |x| x })
[true, false, nil].each { |v| p v.instance_eval { |x| x } }

class TrueClass
  def instance_exec(*) = (r = yield(nil); [r])
end
class FalseClass
  def instance_exec(*) = (yield 1)
end
p b.instance_exec(7) { self.class }
p (!b).instance_exec(7) { self.class }
p b.instance_exec(7) { |x| x }
p (!b).instance_exec(7) { |x| x }
