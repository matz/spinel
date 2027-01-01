# An undef stops both searches. Removal lets both reach Base.
class Base
  def blocked = "base"
  def removed = "base"
end

class Parent < Base
end

class Child < Parent
  def blocked = "child+" + super
  def removed = "child+" + super
end

x = Parent.new
y = Child.new
if ARGV.empty?
  class Parent
    def blocked = "parent"
    def removed = "parent"
  end
end

p x.blocked, y.blocked, x.removed, y.removed
if ARGV.empty?
  class Parent
    undef_method :blocked
    remove_method :removed
  end
end

p (x.blocked rescue $!.message), (y.blocked rescue $!.message)
p x.removed, y.removed
p x.respond_to?(:blocked), Parent.method_defined?(:removed), Parent.instance_methods(false).sort
