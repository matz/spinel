# A Method the run names (obj.method(m), m a Symbol picked at run time)
# handed to instance_exec, class_exec or module_exec as its block takes the
# call's arguments, whatever their kind
module I
  def self.pair(a, b) = [a, b]
  def self.one(x) = x.to_s * 2
end
m = %i[pair].sample
p Object.instance_exec(:a, :b, &I.method(m))
mo = I.method(m)
p Object.instance_exec("s", 1.5, &mo)
n = %i[one].sample
p String.class_exec(:sym, &I.method(n))
p Kernel.module_exec([1], &I.method(n))
