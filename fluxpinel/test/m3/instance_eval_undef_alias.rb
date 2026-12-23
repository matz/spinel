# undef and alias inside instance_eval / instance_exec on an object target
# the object's singleton class rather than mutating the receiver's class or
# enclosing cref.

h = { a: 1, b: 2 }
h.instance_eval { undef :each }
p [:h_each, begin; h.each {}; rescue NoMethodError; :no_method; end]
p [:other_hash, { x: 10 }.map { |k, v| [k, v] }]
p [:h_each_pair, h.each_pair.to_a]

h2 = { a: 1, b: 2 }
h2.instance_exec { alias :my_size :size }
p [:h2_alias, h2.my_size, { c: 3 }.respond_to?(:my_size)]

h3 = { a: 1 }
h3.instance_eval("undef :size; alias :klist :keys")
p [:str_ieval, h3.respond_to?(:size), h3.klist, { a: 1 }.size, { a: 1 }.respond_to?(:klist)]

class Box
  def greet
    :hi
  end
end

b1 = Box.new
b2 = Box.new
b1.instance_eval { alias :hello :greet; undef :greet }
p [:obj_ieval, b1.hello, b1.respond_to?(:greet), b2.greet, b2.respond_to?(:hello)]

# Immediates and frozen literals cannot define singletons; frozen mutable objects raise FrozenError
p [:int_undef, begin; 1.instance_eval { undef :to_s }; rescue => e; [e.class, e.message]; end]
p [:int_alias, begin; 1.instance_eval { alias :x :to_s }; rescue => e; [e.class, e.message]; end]
p [:lit_undef, begin; "abc".instance_eval { undef :upcase }; rescue => e; [e.class, e.message]; end]

s = +"abc"
s.freeze
p [:frz_str_undef, begin; s.instance_eval { undef :upcase }; rescue => e; [e.class, e.message]; end]
p [:frz_str_alias, begin; s.instance_eval { alias :x :upcase }; rescue => e; [e.class, e.message]; end]

fh = { a: 1 }.freeze
p [:frz_hash_undef, begin; fh.instance_eval { undef :each }; rescue => e; [e.class, e.message]; end]

fc = Class.new.freeze
p [:frz_cls_undef, begin; fc.instance_eval { undef :new }; rescue => e; e.class; end]

# Missing method raises NameError without affecting other instances
b3 = Box.new
p [:missing_undef, begin; b3.instance_eval { undef :nope_xyz }; rescue => e; e.class; end]
p [:b3_still_works, b3.greet]

# singleton_method_added and singleton_method_undefined hooks fire on the receiver
class Hooked
  attr_reader :events

  def initialize
    @events = []
  end

  def greet
    :hi
  end

  def singleton_method_added(name)
    @events << [:added, name]
  end

  def singleton_method_undefined(name)
    @events << [:undefined, name]
  end
end

hk = Hooked.new
hk.instance_eval do
  alias :hello :greet
  undef :greet
end
p [:hooks, hk.events, hk.hello, hk.respond_to?(:greet)]
