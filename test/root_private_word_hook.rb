# A `private :name` word on Object closes the call to a class without a method_missing; a class with one takes
# the call, with the name, the arguments and the block, typed or boxed, and a builtin class that has one takes it
# for its own values
class Object
  private :methods, :frozen?
end
class Hooked
  def method_missing(name, *args, &blk) = [:mm, name, args, blk ? blk.call : nil]
  def respond_to_missing?(*) = true
end
class Supering
  def method_missing(name, *args)
    r = super
    [:unreached, r]
  rescue NoMethodError => e
    [:super_raised, e.class, e.name, e.args]
  end
end
class Plain; end
class Integer
  def method_missing(name, *args, &blk) = [:imm, name, args, blk ? blk.call : nil]
end
def closed(o)
  o.methods(false)
rescue NoMethodError => e
  e.message
end
h = Hooked.new
p h.methods, h.methods(1, :a), h.methods(false) { 7 }
p Supering.new.methods(3)
p closed(h), closed(Supering.new), closed(Plain.new), closed("s")
[h, Plain.new, Supering.new, :sym].each { |o| p closed(o) }
n = 7
p n.frozen?, 1.frozen?(false) { 4 }
def frozen_of(o)
  o.frozen?(:x)
rescue NoMethodError => e
  e.message
end
p frozen_of(1), frozen_of(Plain.new), frozen_of("s")
