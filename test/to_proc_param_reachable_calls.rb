# A Symbol an untyped parameter's to_proc converts, passed by a call whose
# receiver's class is not the def's or one under it: the def is in a class
# below the receiver's, in a module, or in a reopened Object, or the call's
# self is a block's.
class Base
  def me = self
end

module Shout
  def in_module(x) = x.to_proc.call("module")
end

class Sub < Base
  include Shout

  def in_sub(x) = x.to_proc.call("sub")
  def through_self = me.in_sub(:upcase)
end

class Object
  def in_object(x) = x.to_proc.call("object")
  def from_object = from_object_arg(:upcase)
end

class Other
  def in_other(x) = x.to_proc.call("other")
  def in_other_self(x) = x.to_proc.call("other self")
  def in_other_exec(x) = x.to_proc.call("other exec")
  def from_object_arg(x) = x.to_proc.call("from object")
end

class Runner
  def eval_bare = Other.new.instance_eval { in_other(:upcase) }
  def eval_self = Other.new.instance_eval { self.in_other_self(:upcase) }
  def exec_bare = Other.new.instance_exec(1) { |_| in_other_exec(:upcase) }
end

bang = proc { |s| s + "!" }

puts Sub.new.in_sub(bang)
puts Sub.new.me.in_sub(:upcase)
puts Sub.new.through_self

puts Sub.new.in_module(bang)
puts Sub.new.me.in_module(:upcase)

puts Runner.new.in_object(bang)
puts Runner.new.in_object(:upcase)

puts Other.new.from_object_arg(bang)
puts Other.new.from_object

puts Other.new.in_other(bang)
puts Runner.new.eval_bare
puts Other.new.in_other_self(bang)
puts Runner.new.eval_self
puts Other.new.in_other_exec(bang)
puts Runner.new.exec_bare
