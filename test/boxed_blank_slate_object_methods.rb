# (Kernel under a condition the run decides comes through a module of the
# program: an include of Kernel itself there is refused at compile time)
module KernelMix
  include ::Kernel
end
class Blank < BasicObject
  def ping = :pong
end

class BlankWithOwn < BasicObject
  def to_s = "custom_blank"
  def nil? = :custom_nil
end

class BlankWithKernel < BasicObject
  include ::Kernel
end

class BlankWithCondKernelMM < BasicObject
  include ::KernelMix if ::ARGV.size >= 0
  def method_missing(m, *a)
    [:cond_mm, m, a]
  end
end

class BlankWithMM < BasicObject
  def method_missing(m, *a)
    [:mm, m, a]
  end
end

class Normal
  def ping = :normal
end

def expect_nme
  yield
rescue NoMethodError
  :nme
end

arr = [Blank.new, "hi", BlankWithOwn.new, BlankWithKernel.new, BlankWithMM.new, Normal.new, nil, BlankWithCondKernelMM.new]
b = arr[0]
s = arr[1]
o = arr[2]
k = arr[3]
m = arr[4]
n = arr[5]
z = arr[6]
ck = arr[7]

p [:ping, b.ping]
p [:equal_self, b.equal?(b)]
p [:equal_other, b.equal?(s)]
p [:id_int, b.__id__.is_a?(Integer)]
p [:bang, !b]
p [:eq, b == b]
p [:neq, b != s]

p [:object_id, expect_nme { b.object_id }]
p [:hash, expect_nme { b.hash }]
p [:nil?, expect_nme { b.nil? }]
p [:frozen?, expect_nme { b.frozen? }]
p [:class, expect_nme { b.class }]
p [:to_s, expect_nme { b.to_s }]
p [:inspect, expect_nme { b.inspect }]
p [:is_a?, expect_nme { b.is_a?(BasicObject) }]
p [:kind_of?, expect_nme { b.kind_of?(BasicObject) }]
p [:instance_of?, expect_nme { b.instance_of?(Blank) }]
p [:respond_to?, expect_nme { b.respond_to?(:ping) }]
p [:ivars, expect_nme { b.instance_variables }]
p [:freeze, expect_nme { b.freeze }]
p [:dup, expect_nme { b.dup }]
p [:clone, expect_nme { b.clone }]
p [:itself, expect_nme { b.itself }]
p [:safe_nav_nil, z&.to_s]
p [:safe_nav_blank, expect_nme { b&.to_s }]

log = []
r = expect_nme { b.is_a?((log << :arg; BasicObject)) }
p [:arg_order, r, log]

log2 = []
r_splat = expect_nme { b.is_a?(*(log2 << :splat; [BasicObject])) }
p [:splat_order, r_splat, log2]

log3 = []
r_kw = expect_nme { b.clone(freeze: (log3 << :kw; false)) }
p [:kw_order, r_kw, log3]

log4 = []
r_blk = expect_nme { b.tap(&(log4 << :blk; proc {})) }
p [:blk_order, r_blk, log4]

tap_ran = false
r2 = expect_nme { b.tap { tap_ran = true } }
p [:tap_skip, r2, tap_ran]

p [:str_to_s, s.to_s]
p [:str_nil?, s.nil?]
p [:str_class, s.class.name]
p [:str_is_a?, s.is_a?(String)]
p [:own_to_s, o.to_s]
p [:own_nil?, o.nil?]
p [:own_hash, expect_nme { o.hash }]
p [:kern_nil?, k.nil?]
p [:kern_is_a?, k.is_a?(Kernel)]
p [:kern_respond, k.respond_to?(:nil?)]
p [:cond_kern_nil?, ck.nil?]
p [:mm_to_s, m.to_s]
p [:norm_class, n.class.name]
p [:norm_nil?, n.nil?]
