# Class-body macros with a `**kwargs` parameter, a `&block` one, and class
# state the macro keeps in instance variables of the class (fluentd's
# config_param, Sequel's plugin options). The `**kwargs` is a Hash the
# compiler knows, so `kwargs[:default]` and a guard on it decide at compile
# time; the statements the compiler does not follow (`@defaults[name] = ...`)
# run as written where the call stands, reading the kwargs Hash as a local
# written there once. Each was refused: "attr_accessor with a non-literal
# name is not supported".
module Configurable
  def self.included(mod)
    mod.extend(ClassMethods)
  end
  module ClassMethods
    def config_param(name, type = :string, **kwargs, &block)
      @params ||= {}
      @params[name] = [type, kwargs]
      @defaults ||= {}
      @defaults[name] = kwargs.fetch(:default, nil) if kwargs.key?(:default)
      attr_accessor(name) unless kwargs[:skip_accessor]
      define_method("#{name}_default") { kwargs[:default] } if kwargs.key?(:default)
    end
    def params = @params
    def defaults = @defaults
  end
  def configure(conf)
    self.class.params.each do |name, (type, kw)|
      v = conf.fetch(name.to_s) { kw[:default] }
      instance_variable_set("@#{name}", v) unless kw[:skip_accessor]
    end
  end
end

class Plugin
  include Configurable
  config_param :tag
  config_param :port, :integer, default: 24224
  config_param :secret, :string, default: "x", skip_accessor: true
end

pl = Plugin.new
pl.configure({"tag" => "t"})
p pl.tag, pl.port, pl.port_default
p pl.respond_to?(:secret), pl.respond_to?(:secret=), pl.respond_to?(:secret_default)
p Plugin.params, Plugin.defaults

# the state is each class's own
class Other
  include Configurable
  config_param :host, :string, default: "localhost"
end
p Other.params, Other.defaults, Other.new.host_default, Plugin.defaults.size

# a `*names` Array a statement left as written reads, and `**opts` passed on
# with a splat (the callee gets a copy); the macro is a module's, extended
module Fields
  def fields(*names, **opts)
    @fields = names
    @options = {**opts}
    names.each { |n| attr_reader n }
    define_method(opts[:reader] || :values) { names.map { |n| instance_variable_get("@#{n}") } }
  end
  def fields_list = @fields
  def options = @options
end
class Record
  extend Fields
  fields :a, :b, required: true
  def initialize(a, b) = (@a, @b = a, b)
end
r = Record.new(1, 2)
p r.a, r.b, r.values, Record.fields_list, Record.options

# no keywords passed: an empty Hash; the guard on it is false
class Plain
  include Configurable
  config_param :name
end
p Plain.params, Plain.defaults, Plain.new.respond_to?(:name=)

# a module body's macro, keeping state in the module's instance variables
module Helpers
  def self.helper(name, **o)
    (@names ||= []) << name
    define_method(name) { o[:v] }
  end
  def self.names = @names
  helper :foo, v: 1
  helper :bar
end
class UsesHelpers
  include Helpers
end
p Helpers.names, UsesHelpers.new.foo, UsesHelpers.new.bar
