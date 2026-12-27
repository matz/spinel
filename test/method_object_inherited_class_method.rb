# A class method taken as an object inside a class method (`method(:tag)`) is
# the calling class's own: one a subclass overrides, one that reaches such a
# method, or one that reads the class's own instance variable.
class Base
  def self.tag = "Base"
  def self.add(a, b = 1) = "Base#{a + b}"
  def self.make = new
  def self.kept = @kept ||= "kept #{name}"
  def self.via = tag

  def self.direct = method(:tag).call
  def self.on_self = self.method(:tag).call
  def self.by_string = method("tag").call
  def self.public_one = public_method(:tag).call
  def self.held
    m = method(:tag)
    m.call
  end
  def self.in_block = [1].map { method(:tag).call }
  def self.as_block = [1, 2].map(&method(:add))
  def self.as_proc = method(:add).to_proc.call(5)
  def self.args = method(:add).call(2, 3)
  def self.facts = [method(:tag).owner, method(:tag).receiver, method(:tag).arity, method(:tag).name]
  def self.maker = method(:make).call.class
  def self.ivar = method(:kept).call
  def self.through = method(:via).call
  def self.computed(n) = method(n).call
  def self.hop = direct
end

class Sub < Base
  def self.tag = "Sub"
  def self.add(a, b = 1) = "Sub#{a * b}"
end

class Plain < Base; end

class Low < Sub
  class << self
    def tag = "Low+" + super
  end
end

[Base, Sub, Plain, Low].each do |k|
  p [k.direct, k.on_self, k.by_string, k.public_one, k.held, k.in_block, k.hop]
  p [k.as_block, k.as_proc, k.args, k.facts]
  p [k.maker, k.ivar, k.through, k.computed(:tag), k.computed(:kept)]
end
p Sub.direct, Low.held, Plain.through

# a method an extended module gives
module Tagged
  def tag = "Tagged"
  def show = method(:tag).call
end
class Ext
  extend Tagged
  def self.tag = "Ext"
end
class ExtSub < Ext
  def self.tag = "ExtSub"
end
class ExtPlain
  extend Tagged
end
p Ext.show, ExtSub.show, ExtPlain.show

# a name only the subclass has
class Lacks
  def self.show = method(:only).call
end
class Has < Lacks
  def self.only = "only"
end
p Has.show
