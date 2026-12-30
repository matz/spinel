# ObjectSpace.each_object and Class#subclasses skip a class or module copy left
# unfinished by a rescued stack overflow or a raised/thrown hook.
class Base
  def hi = :hi
end

class Mid < Base
  @label = :mid
  class << self
    attr_reader :label
  end
  30.times { |i| include Module.new { define_method(:"m#{i}") { i } } }
end

class MyMod < Module
  def label = @label
  def set_label(v) = @label = v
end

ModCopy = MyMod.new do
  30.times { |i| include Module.new { define_method(:"mm#{i}") { i } } }
end
ModCopy.set_label(:mlab)

def copies = (Mid.dup; copies)
def mcopies = (ModCopy.dup; mcopies)
def classes = (Class.new(Base); classes)
def mods = (Module.new; mods)

def overflow
  Fiber.new do
    yield
  rescue SystemStackError
    :overflow
  end.resume
end

# A complete copy is listed by Class, Module, singleton_class, Module subclass and subclasses.
done_cls = Mid.dup
done_mod = ModCopy.dup
p ObjectSpace.each_object(Class).include?(done_cls)
p ObjectSpace.each_object(Module).include?(done_cls)
p ObjectSpace.each_object(Base.singleton_class).include?(done_cls)
p Base.subclasses.include?(done_cls)
p ObjectSpace.each_object(MyMod).include?(done_mod)
p ObjectSpace.each_object(Module).include?(done_mod)

# A stack overflow during dup leaves no half-made class or module in each_object or subclasses.
p overflow { copies }
cls_list = ObjectSpace.each_object(Class).select { |c| c != Base && !c.singleton_class? && c < Base }
p cls_list.size > 1
p cls_list.map { |c| c.new.hi }.uniq
p cls_list.map { |c| [c.new.m0, c.new.m29, c.label] }.uniq

subs = Base.subclasses
p subs.size > 1
p subs.map { |c| c.new.hi }.uniq
p subs.map { |c| [c.new.m0, c.new.m29, c.label] }.uniq

scls_list = ObjectSpace.each_object(Base.singleton_class).select { |c| c != Base && !c.singleton_class? }
p scls_list.map { |c| [c.new.m0, c.new.m29, c.label] }.uniq

p overflow { mcopies }
mod_list = ObjectSpace.each_object(MyMod).to_a
p mod_list.size > 1
p mod_list.map { |m| [m.method_defined?(:mm0), m.method_defined?(:mm29), m.label] }.uniq
mod_list2 = ObjectSpace.each_object(Module).select { |m| m.instance_of?(MyMod) }
p mod_list2.map { |m| [m.method_defined?(:mm0), m.method_defined?(:mm29), m.label] }.uniq

# A stack overflow during Class.new or Module.new leaves no unnamed entry.
p overflow { classes }
p ObjectSpace.each_object(Class).all? { |c| c.inspect.is_a?(String) }
p Base.subclasses.all? { |c| c.inspect.is_a?(String) }
p overflow { mods }
p ObjectSpace.each_object(Module).all? { |m| m.inspect.is_a?(String) }

# A copy whose method_added raises or throws is omitted from each_object and subclasses.
class HookBase; end
class Boom < HookBase
  def one = 1
end
class Boom
  def self.method_added(name) = raise("no #{name}")
end
before = ObjectSpace.each_object(Class).select { |c| !c.singleton_class? && c < HookBase }.size
before_sub = HookBase.subclasses.size
begin
  Boom.dup
rescue RuntimeError => e
  GC.start
  after = ObjectSpace.each_object(Class).select { |c| !c.singleton_class? && c < HookBase }.size
  after_sub = HookBase.subclasses.size
  p e.message, after - before, after_sub - before_sub
end

class ThrowBoom < HookBase
  def one = 1
end
class ThrowBoom
  def self.method_added(name) = throw(:stop, name)
end
before = ObjectSpace.each_object(Class).select { |c| !c.singleton_class? && c < HookBase }.size
before_sub = HookBase.subclasses.size
got = catch(:stop) { ThrowBoom.dup }
GC.start
after = ObjectSpace.each_object(Class).select { |c| !c.singleton_class? && c < HookBase }.size
after_sub = HookBase.subclasses.size
p got, after - before, after_sub - before_sub
