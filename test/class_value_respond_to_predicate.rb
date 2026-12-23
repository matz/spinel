# A class held in a value (x.class, a method's answer) responds to a name
# ending in `?` only when it has the method: the name alone says nothing.
class Plain; end
class Opt
  def self.opt? = "yes"
  def inst? = true
end
module Mod
  def self.mq? = 1
end

class T
  def ok(x)
    return "default" unless x.class.respond_to?(:opt?)
    x.class.opt?
  end
end
[Plain.new, Opt.new].each { |x| p T.new.ok(x) }

def klass(x) = x.class
p klass(Plain.new).respond_to?(:opt?), klass(Opt.new).respond_to?(:opt?)
p klass(Opt.new).respond_to?(:inst?), klass(Opt.new).new.respond_to?(:inst?)
p klass(1).respond_to?(:opt?), klass("s").respond_to?(:empty?), klass([]).respond_to?(:any?)
p klass(Opt.new).respond_to?(:method_defined?), klass(Opt.new).respond_to?(:const_defined?), klass(Opt.new).respond_to?(:instance_of?)
p klass(Opt.new).respond_to?(:frozen?), klass(Opt.new).respond_to?(:nil?)

k = Plain.new.class
puts(k.respond_to?(:opt?) ? "responds" : "does not respond")
p Mod.respond_to?(:mq?), Mod.respond_to?(:opt?), Comparable.respond_to?(:opt?)
