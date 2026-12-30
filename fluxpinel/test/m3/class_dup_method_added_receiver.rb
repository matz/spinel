# Class#dup and Class#clone call method_added on the copy's singleton class
# for copied singleton methods, and on the copy itself for instance methods.

# 1. Subclass with inherited method_added and no class ivars.
class Base1
  def self.method_added(name)
    (@added ||= []) << name
  end
  def self.added = @added
end

class Sub1 < Base1
  def foo = 1
  def self.bar = 2
end
Sub1.remove_instance_variable(:@added)
d1 = Sub1.dup
p [:sub_dup, d1.added, d1.singleton_class.instance_variable_get(:@added)]
c1 = Sub1.clone
p [:sub_clone, c1.added, c1.singleton_class.instance_variable_get(:@added)]

# 2. Class defining method_added after its methods has no ivars copied over dv.
class Plain
  def foo = 1
  def self.bar = 2
  def self.method_added(name)
    (@added ||= []) << name
  end
  def self.added = @added
end
p [:plain_dup, Plain.dup.added]
p [:plain_clone, Plain.clone.added]

# 3. Receiver identity and singleton_class? during and after the hook.
$ev = []
class Base2
  def self.method_added(name)
    $ev << [self, self.singleton_class?, self.is_a?(Class), name]
  end
end
class Sub2 < Base2
  def foo = 1
  def self.bar = 2
end
$ev.clear
d2 = Sub2.dup
p [:sub2_ev, $ev.map { |s, sc, ic, n| [s.equal?(d2), s.equal?(d2.singleton_class), sc, ic, n] }]
p [:sub2_after, d2.singleton_class.singleton_class?, d2.singleton_class.respond_to?(:method_added)]

# 4. Calling another class method and super inside method_added on the singleton class.
class Actions
  class << self
    def added = @added ||= []
    def method_added(name)
      super
      added << [name, name.to_s.size]
    end
  end
end
class Pages < Actions
  def index = :index
  def self.build = new
end
Pages.added.clear
d3 = Pages.dup
p [:pages_dup, d3.added, d3.singleton_class.instance_variable_get(:@added)]

# 5. Singleton class ivars are copied before method_added runs on the singleton class.
class Base5
  def self.method_added(name)
    (@log ||= []) << name
  end
end
class Sub5 < Base5
  def foo = 1
  def self.bar = 2
end
Sub5.singleton_class.instance_variable_set(:@sc_iv, 42)
Sub5.singleton_class.instance_variable_set(:@log, [:preset])
d5 = Sub5.dup
p [:sub5_dup, d5.singleton_class.instance_variable_get(:@sc_iv), d5.singleton_class.instance_variable_get(:@log)]

# 6. Exception in method_added during dup unwinds cleanly and a later dup works.
$boom = false
class Base6
  def self.method_added(name)
    raise "stop #{name}" if $boom
  end
end
class Sub6 < Base6
  def foo = 1
  def self.bar = 2
end
$boom = true
err = begin; Sub6.dup; nil; rescue RuntimeError => e; e.message; end
$boom = false
d6 = Sub6.dup
p [:sub6_exc, err, d6.new.foo, d6.bar]

# 7. Extended hook module.
$hev = []
module Hook
  def method_added(name)
    $hev << [self, name]
  end
end
class Ext
  extend Hook
  def foo = 1
  def self.bar = 2
end
$hev.clear
d7 = Ext.dup
p [:ext_dup, $hev.map { |s, n| [s.equal?(d7), s.equal?(d7.singleton_class), n] }]
