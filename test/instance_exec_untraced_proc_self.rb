# instance_exec, instance_eval and class_exec of a Proc value the compiler
# does not trace to one literal: the body runs with the receiver as self.
class Source
  def initialize(v) = @v = v
  def v = @v
  def mk = proc { |x| [self.class, v, x] }
  def self.cm = proc { name }
  def self.ivp = proc { @v }
  def self.scaled(k) = lambda { |x| v * k + x }
end

class Target
  def initialize(v) = @v = v
  def v = @v * 10
end

class Runner < Source
  held = Source.scaled(1)
  define_method(:by_local) { |a| instance_exec(a, &held) }
  $held = Source.scaled(2)
  def by_global(a) = instance_exec(a, &$held)
end

pr = Source.new(1).mk
p pr.call(0)
p Target.new(2).instance_exec(3, &pr)
p Target.new(4).instance_eval(&Source.ivp)
p Target.class_exec(&Source.cm)
p String.class_exec(&Source.cm)
c = Source.cm
p Source.instance_eval(&c), Target.instance_eval(&c)
p Runner.new(5).by_local(1), Runner.new(5).by_global(1)
begin
  Object.new.instance_exec(1, &pr)
rescue NameError => e
  p e.class
  puts e.message
end
