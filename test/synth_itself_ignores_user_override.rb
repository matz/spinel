# Compiler-synthesized identity wrappers (e.g. from class_eval, instance_eval,
# and other desugars that rewrite a call into `recv.itself`) must always return
# the receiver rather than dispatching to a user-defined `itself` method
# (private, public, attr_reader, or class method). Explicit user calls to
# `.itself` must still dispatch normally.

class C
end

class PrivItself
  def tag = :priv_obj
  private
  def itself = 99
end

class PubItself
  def tag = :pub_obj
  def itself = :pub_override
end

class AttrItself
  attr_reader :itself
  def initialize(v)
    @itself = v
  end
end

class ClsItself
  def self.itself = :cls_override
end

class Blank < BasicObject
  def ping = :pong
end

# 1. class_eval returning an instance whose class defines private #itself
x = C.class_eval { PrivItself.new }
p [:priv_class, x.class, x.tag]

# 2. class_eval returning an instance whose class defines public #itself
y = C.class_eval { PubItself.new }
p [:pub_class, y.class, y.tag, y.itself]

# 3. class_eval returning an instance whose class defines attr_reader :itself
z = C.class_eval { AttrItself.new(:attr_val) }
p [:attr_class, z.class, z.itself]

# 4. class_eval returning a Class that defines self.itself
k = C.class_eval { ClsItself }
p [:cls_eval, k, ClsItself.itself]

# 5. instance_eval returning instances with private/public #itself
p [:ie_priv, C.new.instance_eval { PrivItself.new }.class]
p [:ie_pub, C.new.instance_eval { PubItself.new }.class]

# 6. Boxed values returned from class_eval
arr = [PrivItself.new, PubItself.new]
b0 = C.class_eval { arr[0] }
b1 = C.class_eval { arr[1] }
p [:boxed_priv, b0.class]
p [:boxed_pub, b1.class, b1.itself]

# 7. Blank-slate instance returned from class_eval
bl = C.class_eval { Blank.new }
p [:blank_ping, bl.ping]

# 8. Explicit .itself on PrivItself still raises NoMethodError (private)
p [:explicit_priv, (begin; PrivItself.new.itself; rescue NoMethodError; :nme; end)]
p [:explicit_send_priv, PrivItself.new.send(:itself)]
