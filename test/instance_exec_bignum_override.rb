# Integer's own instance_exec and instance_eval run for a boxed Bignum too.
class Object
  def instance_eval(*) = (yield 1)
end
class Integer
  def instance_eval(*) = (yield 2)
  def instance_exec(a); yield a; end
end
[3, 2**70].each { |x| p x.instance_exec(1) { |v| v + 1 } }
[3, 2**70, "s"].each { |x| p x.instance_eval { |v| v } }
