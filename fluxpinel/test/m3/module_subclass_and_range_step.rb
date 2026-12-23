# Module subclasses: initialize, ivars, super, include/prepend, naming, Class.new(Module)
class TaggedModule < Module
  attr_reader :tag

  def initialize(tag)
    @tag = tag
    super() do
      define_method(:module_tag) { tag }
    end
  end

  def describe
    "TaggedModule:#{@tag}"
  end
end

m = TaggedModule.new("alpha")
p [m.class, m.is_a?(TaggedModule), m.is_a?(Module), m.is_a?(Class), m.tag, m.describe]
p m.name

class Host; end
Host.include(m)
p Host.new.module_tag

class SubTagged < TaggedModule
  def initialize(tag)
    super(tag + "-sub")
  end

  def describe
    "Sub(" + super + ")"
  end
end

sm = SubTagged.new("beta")
p [sm.class, sm.is_a?(SubTagged), sm.is_a?(TaggedModule), sm.is_a?(Module), sm.tag, sm.describe]

class SubHost; end
SubHost.include(sm)
p SubHost.new.module_tag

NAMED_TAGGED = TaggedModule.new("gamma")
p [NAMED_TAGGED.name, NAMED_TAGGED.tag]

anon_sub = Class.new(Module) do
  def label
    "anon-sub"
  end
end
am = anon_sub.new { def greet; "hi"; end }
p [am.is_a?(anon_sub), am.is_a?(Module), am.label]
class GreetHost; end
GreetHost.include(am)
p GreetHost.new.greet

begin
  TaggedModule.allocate
rescue NoMethodError => e
  puts "alloc: #{e.class}"
end

# Binding builtin module UnboundMethods via define_method
module AttrLike
  define_method(:respond_to_without_attrs?, Kernel.instance_method(:respond_to?))

  def respond_to?(name, include_all = false)
    return true if name == :virtual_attr
    respond_to_without_attrs?(name, include_all)
  end
end

class Record
  include AttrLike
  def real_attr; 1; end
end

rec = Record.new
p [rec.respond_to?(:real_attr), rec.respond_to?(:virtual_attr), rec.respond_to?(:missing)]
p [rec.respond_to_without_attrs?(:real_attr), rec.respond_to_without_attrs?(:virtual_attr)]

begin
  Class.new do
    define_method(:bad, String.instance_method(:upcase))
  end
rescue TypeError => e
  puts "bind_str: #{e.class}: #{e.message}"
end

# Endless and finite ObjRange#step and #%
t0 = Time.utc(2026, 1, 1, 0, 0, 0)
p (t0..).step(3600).take(3).map(&:hour)
p (t0..).step(3600).first(3).map(&:hour)
p ((t0..) % 3600).take(3).map(&:hour)
p (t0..(t0 + 7200)).step(3600).to_a.map(&:hour)

hours = []
(t0..(t0 + 7200)).step(3600) { |t| hours << t.hour }
p hours

begin
  (..t0).step(3600).take(1)
rescue ArgumentError => e
  puts "beginless_step: #{e.class}: #{e.message}"
end

# an instance of a Module subclass runs the hooks of its class, and dup keeps it one
class Hooks < Module
  attr_reader :seen
  def initialize(tag)
    super()
    @seen = [tag]
  end
  def included(base) = @seen << :included
  def extended(obj) = @seen << :extended
end
hm = Hooks.new(:h)
Class.new { include hm }
Object.new.extend(hm)
p hm.seen, hm.dup.class, hm.clone.class

# Module#initialize is private, and super in a module's own initialize is nil
module Plain
  def self.initialize = super
end
p Plain.initialize
begin
  Kernel.initialize
rescue NoMethodError => e
  puts e.message
end

# step walks toward the end only, as CRuby
Stepped = Struct.new(:v) do
  include Comparable
  def <=>(o) = v <=> o.v
  def succ = Stepped.new(v + 1)
  def +(n) = Stepped.new(v + n)
end
up = Stepped.new(1)..Stepped.new(7)
p up.step(-1).to_a, up.step(0).to_a, up.step(-2).first
p (Stepped.new(7)..Stepped.new(1)).step(-3).map(&:v)
p (Stepped.new(7)...Stepped.new(1)).step(-3).map(&:v), (Stepped.new(3)..Stepped.new(3)).step(-1).map(&:v)
begin
  (..Stepped.new(1)).step(2) { }
rescue ArgumentError => e
  puts e.message
end
