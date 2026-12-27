# ActiveSupport::Concern's hooks in a program that also sets instance variables
# and calls methods by computed names: the hooks run, and harmless computed
# names on modules and instances behave as in CRuby. Runtime NotImplementedError
# guards are verified without fallback in concern_hook_computed_name_guards.rb.
module Concern
  def self.extended(base)
    base.instance_variable_set(:@_dependencies, [])
  end

  def append_features(base)
    if base.instance_variable_defined?(:@_dependencies)
      base.instance_variable_get(:@_dependencies) << self
      false
    else
      return false if base < self
      @_dependencies.each { |dep| base.include(dep) }
      super
      base.class_eval(&@_included_block) if instance_variable_defined?(:@_included_block)
    end
  end

  def included(base = nil, &block)
    if base.nil?
      @_included_block = block
    else
      super
    end
  end
end

class Module
  def constant_reader(name) = class_eval("def #{name} = :#{name}")
end

class Object
  def attempt(*args, **kw, &block)
    public_send(*args, **kw, &block) if respond_to?(args.first)
  end
end

class Proxy
  def initialize(target) = @target = target
  def forward(...)
    @target.__send__(...)
  end
  def forward_to(name, ...)
    @target.__send__(name, ...)
  end
end

class CounterName
  attr_reader :calls
  def initialize(str)
    @str = str
    @calls = 0
  end
  def to_str
    @calls += 1
    @str
  end
end

class FlipToStr
  attr_reader :calls
  def initialize(first, second)
    @first = first
    @second = second
    @calls = 0
  end
  def to_s = "harmless"
  def to_str
    @calls += 1
    @calls == 1 ? @first : @second
  end
end

class Settings
  attr_accessor :size, :mode
  constant_reader :kind
  def initialize(values)
    values.each { |name, value| instance_variable_set("@#{name}", value) }
  end
  def apply(values) = values.each { |name, value| public_send("#{name}=", value) }
  def add(x, y = 1, by: 1) = (x + y) * by
end

def set_on(object, name, value) = object.instance_variable_set(name, value)
def call_on(object, name, *args) = object.send(name, *args)
def method_on(object, name) = object.method(name)

module Tagged
  extend Concern
  included { def tag = "tag of #{self.class}" }
end

module Named
  extend Concern
  include Tagged
  included do
    attr_accessor :name
    def label = "#{name} #{tag}"
  end
end

class Person
  include Named
end

person = Person.new
person.name = "Ann"
p person.label, Person.include?(Tagged)

settings = Settings.new({ size: 1, mode: :fast })
settings.apply({ size: 2 })
p settings.size, settings.mode, settings.kind
p settings.attempt(:add, 1, 2, by: 3), settings.attempt("add", 4), settings.attempt(:missing)
p Proxy.new([1, 2]).forward(:map) { |x| x + 1 }, Proxy.new(settings).forward_to(:add, 5, by: 2)
p call_on(settings, :add, 1, 1), method_on(settings, "size").call
set_on(settings, "@size", 9)
p settings.size
set_on(Settings, :@other, 4)
set_on(Tagged, :@other, 5)
p Tagged.instance_variable_get(:@other)
p call_on(Concern, :name)

c_iv = CounterName.new("@count_ok")
p [:counter_ivar, set_on(Settings, c_iv, 11), Settings.instance_variable_get(:@count_ok), c_iv.calls]
f_iv = FlipToStr.new("@flip_ok", "@_dependencies")
p [:flip_ivar, set_on(Tagged, f_iv, 22), Tagged.instance_variable_get(:@flip_ok), f_iv.calls]

class Other
  include Named
end
p Other.new.tag
