# instance_exec and instance_eval defined in Module run on a class or a module held among other values.
class Module
  def instance_exec(*) = [:own, name]
  def instance_eval(*) = [:own_eval, name]
end
class Held; end
[Held, Kernel, 4].each { |x| p x.instance_exec(8) if x.is_a?(Module) }
[Kernel, "s"].each { |x| p x.instance_eval if x != "s" }
p Held.instance_exec(8)
