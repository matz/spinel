# a def in a stored block that class_eval runs on a class (ActiveSupport.on_load):
# the method is there from the run on, on the class it ran on and its subclasses
module Lazy
  def self.extended(base)
    base.class_eval do
      @hooks = Hash.new { |h, k| h[k] = [] }
      @loaded = Hash.new { |h, k| h[k] = [] }
    end
  end

  def run_load_hooks(name, base)
    @loaded[name] << base
    @hooks[name].each { |options, block| execute_hook(base, options, block) }
  end

  def on_load(name, options = {}, &block)
    @loaded[name].each { |base| execute_hook(base, options, block) }
    @hooks[name] << [options, block]
  end

  def execute_hook(base, options, block)
    if options[:yield]
      block.call(base)
    elsif base.is_a?(Module)
      base.class_eval(&block)
    else
      base.instance_eval(&block)
    end
  end
end

module AS
  extend Lazy
end

module Lib
  K = "const"
  class Rec
    def hi = "old"
    AS.run_load_hooks(:rec, self)
  end
  AS.on_load(:rec) { def tag = "tag #{K}" }
end

class User < Lib::Rec
  def hi = "user " + super
end

class Other
  def self.equal?(o) = true
end

p User.new.hi, User.new.respond_to?(:late), Lib::Rec.new.tag
n = 5
AS.on_load(:rec) do
  n += 1
  def late(x = 1) = "late #{x} #{self.class}"
  def hi = "new"
  p [self, n]
end
p User.new.late, User.new.late(2), User.new.hi, Lib::Rec.new.public_send(:hi)
p Lib::Rec.instance_methods(false).sort, Lib::Rec.instance_method(:tag).owner

# another hook of the same names, on a class whose equal? answers true
AS.on_load(:other) { def late = "other"; def value=(v); @v = v; end; def [](i) = [@v, i] }
p Other.new.respond_to?(:late), User.new.late
AS.run_load_hooks(:other, Other)
o = Other.new
o.value = 3
p o.late, o[4], User.new.late

# hooks of one name in both orders
class One; end
class Two; end
AS.on_load(:ab) { def order = "a" }
AS.on_load(:ab) { def order = "b" }
AS.on_load(:b) { def order = "b" }
AS.on_load(:b) { def order = "a" }
AS.run_load_hooks(:ab, One)
AS.run_load_hooks(:b, Two)
p One.new.order, Two.new.order

# a plain call of the block puts the method where the block stands
AS.on_load(:plain, yield: true) { |b| def plain = "plain #{self}"; p b }
class Home
  AS.on_load(:plain, yield: true) { |b| def home = "home" }
end
p Home.new.respond_to?(:home)
AS.run_load_hooks(:plain, Two)
p plain, Home.new.home, Two.new.respond_to?(:home), Two.new.respond_to?(:plain)
p AS.singleton_methods.sort, Home.singleton_methods, Home.methods(false)

# attr_* in a hook
class Conf; end
AS.on_load(:conf) { attr_accessor :zone, :lang }
p Conf.new.respond_to?(:zone)
AS.run_load_hooks(:conf, Conf)
cf = Conf.new
cf.zone = "UTC"
p cf.zone, cf.lang, Conf.instance_methods(false).sort, Two.new.respond_to?(:zone)

# a Proc read from an Array or a Hash, beside blocks that stay where they are
class Listed; end
class Keyed; end
PROCS = [proc { def first = "first" }, proc { def second = "second #{first}" }]
TABLE = { a: proc { def keyed = "keyed" } }
def eval_on(k, pr) = k.class_eval(&pr)
eval_on(Listed, PROCS[0])
p Listed.new.first, Listed.new.respond_to?(:second)
eval_on(Listed, PROCS[1])
eval_on(Keyed, TABLE[:a])
p Listed.new.second, Keyed.new.keyed, Keyed.new.respond_to?(:first)
class Keyed
  define_method(:mk) { def made = "made" }
end
Keyed.new.mk
p Keyed.new.made
[1].each do |i|
  def outer = inner
  def inner = "inner"
end
def yielder = yield
yielder { def yielded = "yielded" }
p Object.new.send(:outer), Object.new.send(:yielded)
class Early
  AS.on_load(:early) { def soon = 1 }
end
begin
  p Listed.instance_method(:soon).owner
rescue NameError => e
  puts e.message
end
AS.run_load_hooks(:early, Listed)
p Listed.instance_method(:soon).owner
