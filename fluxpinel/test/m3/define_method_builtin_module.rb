# define_method and define_singleton_method with builtin Methods and
# UnboundMethods: a method owned by a builtin module (Kernel, Enumerable)
# binds to modules and classes, while a method owned by a builtin class
# checks inheritance.

module AttrCheck
  define_method(:respond_to_without_attributes?, Kernel.instance_method(:respond_to?))
  define_method(:orig_to_s, Object.instance_method(:to_s))
  define_method(:pick_items, Enumerable.instance_method(:select))
end

class Item
  include AttrCheck

  def respond_to?(_name, _priv = false)
    false
  end

  def each
    yield 1
    yield 2
    yield 3
  end
end

item = Item.new
p [:override_rt, item.respond_to?(:each), item.respond_to_without_attributes?(:each)]
p [:missing_rt, item.respond_to_without_attributes?(:no_such_method)]
p [:orig_to_s, item.orig_to_s.start_with?("#<Item:")]
p [:enum_select, item.pick_items(&:odd?)]

# Bound Method whose owner is Kernel binds to a module or class.
obj_rt = Object.new.method(:respond_to?)
mod_from_bound = Module.new do
  define_method(:bound_rt, obj_rt)
end
cls_from_bound = Class.new do
  include mod_from_bound
  def respond_to?(*); false; end
end
p [:bound_kernel, cls_from_bound.new.respond_to?(:to_s), cls_from_bound.new.bound_rt(:to_s)]

# Builtin module method binds to a BasicObject subclass as well.
bare_cls = Class.new(BasicObject) do
  define_method(:bare_rt, Kernel.instance_method(:respond_to?))
end
p [:bare_defined, bare_cls.method_defined?(:bare_rt)]

# Builtin class method rejects unrelated modules and classes, accepts subclasses.
[
  [:str_on_mod, proc { Module.new { define_method(:u, String.instance_method(:upcase)) } }],
  [:str_on_cls, proc { Class.new { define_method(:u, String.instance_method(:upcase)) } }],
  [:bound_str_on_mod, proc { m = "hi".method(:upcase); Module.new { define_method(:u, m) } }],
  [:bound_arr_map_on_mod, proc { m = [1].method(:map); Module.new { define_method(:m, m) } }],
  [:basic_on_mod, proc { Module.new { define_method(:id, BasicObject.instance_method(:__id__)) } }],
  [:class_new_on_mod_sing, proc { Module.new.define_singleton_method(:mk, Class.instance_method(:new)) }],
  [:str_on_cls_sing, proc { Class.new.define_singleton_method(:u, String.instance_method(:upcase)) }],
].each do |tag, fn|
  begin
    fn.call
    p [tag, :ok]
  rescue TypeError => e
    p [tag, e.class, e.message]
  end
end

sub_str = Class.new(String) do
  define_method(:loud, String.instance_method(:upcase))
end
p [:sub_str, sub_str.new("abc").loud]

# define_singleton_method with builtin module and matching class methods.
o = Object.new
o.define_singleton_method(:rt, Kernel.instance_method(:respond_to?))
p [:obj_dsm_kernel, o.rt(:to_s)]

c = Class.new
c.define_singleton_method(:mod_name, Module.instance_method(:name))
c.define_singleton_method(:rt, Kernel.instance_method(:respond_to?))
p [:cls_dsm, c.mod_name, c.rt(:new)]

m = Module.new
m.define_singleton_method(:mod_name, Module.instance_method(:name))
p [:mod_dsm, m.mod_name]

# An alias of `name`: in the host build `name` is the symbol with the id 0.
class Module; alias_method :mod_name2, :name; end
p [:alias_name, String.mod_name2, Module.instance_method(:mod_name2).original_name]
class OwnName
  def name = "own"
  alias_method :nm, :name
end
p [:alias_own_name, OwnName.new.nm, OwnName.instance_method(:nm).original_name]
p [:sym_proc_name, :name.to_proc.parameters, proc(&:name).parameters, :name.to_proc.call(String)]

s = +"hi"
s.define_singleton_method(:loud, String.instance_method(:upcase))
p [:str_dsm, s.loud]

class Unrelated
  define_method(:same_value, Comparable.instance_method(:==))
  def <=>(_other) = 0
end
p [:cmp_unincluded, Unrelated.new.same_value(Unrelated.new)]

class SingleEachSel
  def self.each
    yield 1
    yield 2
    yield 3
  end
  define_singleton_method(:sel, Enumerable.instance_method(:select))
end
p [:single_each_sel, SingleEachSel.sel { |x| x.odd? }]

class StateEach
  include Enumerable

  attr_reader :state

  def each
    yield 1
    @state = 2
    yield 2
    yield 3
  end
end
seen = []
state_each = StateEach.new
state_each.select { |x| seen << [x, state_each.state]; x.odd? }
p [:select_streams, seen]

class BoundBreak
  define_method(:sel, Enumerable.instance_method(:select))
  def each
    yield 1
    yield 2
    yield 3
  end
end
p [:bound_break, BoundBreak.new.sel { |x| break :stopped if x == 2; true }]
