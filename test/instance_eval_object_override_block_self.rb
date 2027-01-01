# Object's instance_eval and BasicObject's instance_exec yield with the self of the
# block's method, where the receiver's class has a method of the name the block calls.
class Object
  def instance_eval; yield 1; end
end
class BasicObject
  def instance_exec(*) = (yield 2)
end
class T
  def me = 5
  def ev(o) = o.instance_eval { me }
  def ex(o) = o.instance_exec(8) { |v| [v, me] }
end
class U
  def me = 6
  def ev(o) = o.instance_eval { |v| [v, me] }
  def ex(o) = o.instance_exec(8) { me }
end
class O; def me = 7; end
p T.new.ev(O.new)
p T.new.ex(O.new)
p U.new.ev("s")
p U.new.ex(nil)
