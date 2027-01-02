# `self.class.m` in an instance_eval block where the receiver's class answers m: by method_missing, from a superclass,
# by an extended module, by a later def, or by a method of Class's. None is a NoMethodError.
class Ghost
  def self.method_missing(name, *args) = [name, args.size]
  def self.respond_to_missing?(name, all = false) = true
end
p Ghost.new.instance_eval { self.class.flow(1) }
class Top
  def self.flow(a) = [:top, a]
end
class Under < Top
end
p Under.new.instance_eval { self.class.flow(1) }
module Flowing
  def flow(a) = [:mod, a]
end
class Ext
  extend Flowing
end
p Ext.new.instance_eval { self.class.flow(2) }
class Late
end
def Late.flow(a) = [:late, a]
p Late.new.instance_eval { self.class.flow(3) }
class Class
  def every(a) = [:every, a]
end
class Holder
  def self.every(a) = [:own, a]
end
p Ext.new.instance_eval { self.class.every(4) }
p Holder.new.instance_eval { self.class.every(5) }
