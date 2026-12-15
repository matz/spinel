# extend calls extend_object of the module, then extended; the builtin
# extend_object does the extending

module Plain
  def plain = :plain
end

module Hooked
  def self.extend_object(obj)
    puts "extend_object #{obj.class}"
    super
  end

  def self.extended(obj) = puts("extended #{obj.class}")
  def hooked = :hooked
end

o = Object.new
p o.extend(Hooked).equal?(o), o.hooked, o.singleton_class.include?(Hooked)
class Cls; end
Cls.extend(Hooked)
p Cls.hooked, Cls.singleton_class.include?(Hooked)

# an extend_object that does not call super leaves the object as it is
module Refuse
  def self.extend_object(obj) = puts("refused #{obj.class}")
  def self.extended(obj) = puts("extended #{obj.class}")
  def refused = :refused
end
r = Object.new
r.extend(Refuse)
p r.respond_to?(:refused), r.singleton_class.include?(Refuse)

# a direct call extends
p Plain.send(:extend_object, r).equal?(r), r.plain

# extend_object of a module that another module extends
module Concern2
  def extend_object(obj)
    puts "concern extend_object"
    super
  end
end
module Mixin
  extend Concern2
  def mixin = :mixin
end
m = Object.new
m.extend(Mixin)
p m.mixin

# each module, the last one first
module X1
  def self.extend_object(o)
    puts "X1"
    super
  end
end
module X2
  def self.extend_object(o)
    puts "X2"
    super
  end
end
Object.new.extend(X1, X2)

# an immediate receiver of the builtin extend_object
[5, :sym, 1.5].each do |v|
  Module.new.send(:extend_object, v)
rescue TypeError => e
  p [v, e.message]
end
module Ext1
  def ext1 = :ext1
end
p Ext1.send(:extend_object, nil)
p nil.ext1
module Ext2
  def self.extend_object(o) = super
end
Ext2.send(:extend_object, 7) rescue p $!.class
p Ext1.send(:extend_object, true).equal?(true)
