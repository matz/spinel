# Self-receiver definers (define_method, attr_*) in an inherited class method
# define on whichever class receives the call, keeping Base and sibling
# subclasses isolated while descendants of the receiver inherit the new method.

class Base
  def self.add_m
    define_method(:m) { :ok }
    nil
  end

  def self.setup_m
    add_m
    nil
  end

  def self.add_attrs
    attr_accessor :x
    attr_reader :y
    nil
  end
end

class Sub < Base
  def initialize(v = 0)
    @y = v
  end
end

class Sub2 < Base; end
class SubSub < Sub; end

p [Base.new.respond_to?(:m), Sub.new.respond_to?(:m), Sub2.new.respond_to?(:m), SubSub.new.respond_to?(:m)]
p [Base.method_defined?(:m, false), Sub.method_defined?(:m, false), Sub2.method_defined?(:m, false), SubSub.method_defined?(:m, false)]
p [Base.instance_methods(false), Sub.instance_methods(false), Sub2.instance_methods(false), SubSub.instance_methods(false)]

begin
  Sub.new.m
rescue NoMethodError
  puts :sub_before_raised
end

Sub.setup_m

p [Base.new.respond_to?(:m), Sub.new.respond_to?(:m), Sub2.new.respond_to?(:m), SubSub.new.respond_to?(:m)]
p [Base.method_defined?(:m), Sub.method_defined?(:m), Sub2.method_defined?(:m), SubSub.method_defined?(:m)]
p [Base.method_defined?(:m, false), Sub.method_defined?(:m, false), Sub2.method_defined?(:m, false), SubSub.method_defined?(:m, false)]
p [Base.instance_methods(false), Sub.instance_methods(false), Sub2.instance_methods(false), SubSub.instance_methods(false)]
p [Sub.new.m, SubSub.new.m]

begin
  Base.new.m
rescue NoMethodError
  puts :base_still_raised
end

# attr_accessor / attr_reader isolation
p [Base.new.respond_to?(:x), Sub.new(10).respond_to?(:x), Sub2.new.respond_to?(:x)]
Sub.add_attrs
s = Sub.new(42)
s.x = 7
p [s.x, s.y]
p [Base.new.respond_to?(:x), Sub2.new.respond_to?(:x)]

# Overriding a superclass method on one subclass, then on Base
class OvBase
  def v = :base
  def self.add_v
    define_method(:v) { :added }
    nil
  end
end
class OvA < OvBase; end
class OvB < OvBase; end

p [OvBase.new.v, OvA.new.v, OvB.new.v]
OvA.add_v
p [OvBase.new.v, OvA.new.v, OvB.new.v]
OvBase.add_v
p [OvBase.new.v, OvA.new.v, OvB.new.v]

# Replacing a subclass's own method (previously test/reject/define_method_late_replaces_subclass.rb)
class FancyBase
  def self.make_fancy! = define_method(:show) { |x| "fancy #{x}" }
end
class FancySub < FancyBase
  def show(x) = "plain #{x}"
end
p FancySub.new.show(1)
FancySub.make_fancy!
p FancySub.new.show(2)

# class << self and dynamic class receiver
class DynBase
  class << self
    def install
      define_method(:tag) { :installed }
      nil
    end
  end
end
class DynA < DynBase; end
class DynB < DynBase; end

k = ARGV.length == 0 ? DynA : DynB
k.install
p [DynBase.new.respond_to?(:tag), DynA.new.respond_to?(:tag), DynB.new.respond_to?(:tag)]
p DynA.new.tag
