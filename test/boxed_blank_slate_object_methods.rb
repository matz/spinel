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

class BlankWithMM < BasicObject
  def method_missing(m, *a)
    [:mm, m, a]
  end
end

class Normal
  def ping = :normal
end

arr = [Blank.new, "hi", BlankWithOwn.new, BlankWithKernel.new, BlankWithMM.new, Normal.new, nil]
b = arr[0]
s = arr[1]
o = arr[2]
k = arr[3]
m = arr[4]
n = arr[5]
z = arr[6]

p [:ping, b.ping]
p [:equal_self, b.equal?(b)]
p [:equal_other, b.equal?(s)]
p [:id_int, b.__id__.is_a?(Integer)]
p [:bang, !b]
p [:eq, b == b]
p [:neq, b != s]

p [:object_id, (b.object_id rescue :nme)]
p [:hash, (b.hash rescue :nme)]
p [:nil?, (b.nil? rescue :nme)]
p [:frozen?, (b.frozen? rescue :nme)]
p [:class, (b.class rescue :nme)]
p [:to_s, (b.to_s rescue :nme)]
p [:inspect, (b.inspect rescue :nme)]
p [:is_a?, (b.is_a?(BasicObject) rescue :nme)]
p [:kind_of?, (b.kind_of?(BasicObject) rescue :nme)]
p [:instance_of?, (b.instance_of?(Blank) rescue :nme)]
p [:respond_to?, (b.respond_to?(:ping) rescue :nme)]
p [:ivars, (b.instance_variables rescue :nme)]
p [:freeze, (b.freeze rescue :nme)]
p [:dup, (b.dup rescue :nme)]
p [:clone, (b.clone rescue :nme)]
p [:itself, (b.itself rescue :nme)]
p [:safe_nav_nil, z&.to_s]
p [:safe_nav_blank, (b&.to_s rescue :sn_nme)]

log = []
r = (b.is_a?((log << :arg; BasicObject)) rescue :arg_nme)
p [:arg_order, r, log]
tap_ran = false
r2 = (b.tap { tap_ran = true } rescue :tap_nme)
p [:tap_skip, r2, tap_ran]

p [:str_to_s, s.to_s]
p [:str_nil?, s.nil?]
p [:str_class, s.class.name]
p [:str_is_a?, s.is_a?(String)]
p [:own_to_s, o.to_s]
p [:own_nil?, o.nil?]
p [:own_hash, (o.hash rescue :nme)]
p [:kern_nil?, k.nil?]
p [:kern_is_a?, k.is_a?(Kernel)]
p [:kern_respond, k.respond_to?(:nil?)]
p [:mm_to_s, m.to_s]
p [:norm_class, n.class.name]
p [:norm_nil?, n.nil?]
