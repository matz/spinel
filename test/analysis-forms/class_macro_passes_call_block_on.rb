# A macro that passes its block on, `proxy.config_param(name, &block)`,
# called with a block: the statement left as written passes the call's
# block, whose self is the class, as the call's is.
# The macro form runs the rest, so the attr_* calls of a name the call
# gives define on the calling class.
RESERVED = %w[@type @id].freeze

class Proxy
  def initialize(name) = (@name = name; @params = {})
  def config_param(name, type = nil, **kwargs, &block)
    @params[name] = [type, kwargs, (yield("10") if block_given?)]
  end
  attr_reader :params
end

module Configurable
  def self.included(mod) = mod.extend(ClassMethods)

  module ClassMethods
    def configure_proxy_map = (@map ||= {})
    def configure_proxy(mod_name) = (configure_proxy_map[mod_name] ||= Proxy.new(mod_name))
    def config_param(name, type = nil, **kwargs, &block)
      configure_proxy(self.name).config_param(name, type, **kwargs, &block)
      attr_accessor(name) unless kwargs[:skip_accessor] || RESERVED.include?(name.to_s)
    end
  end
end

class SystemConfig
  include Configurable
  config_param :file_permission, default: nil do |v|
    base = 8
    v.to_i(base)
  end
  config_param(:dir_permission) { |v| v.to_i(16) }
  config_param :label, :string, default: "x"
  config_param(:secret, skip_accessor: true) { |v| v * 2 }
  config_param(:@type) { |v| "#{v}!" }
  def self.scale = 3
  config_param(:scaled) { |v| v.to_i * scale }
  config_param(:owner) { |_| name }
end

p SystemConfig.configure_proxy("SystemConfig").params
p SystemConfig.instance_methods(false).sort
p SystemConfig.method_defined?(:secret), SystemConfig.new.respond_to?(:scaled=)
s = SystemConfig.new
s.file_permission = 0o755
p s.file_permission

# an inherited class method that hands the block to an iterator, and one
# that takes the block but passes it nowhere
class Base
  def self.each_param(name, &block)
    [name, :"#{name}_alt"].each(&block)
    attr_reader(name)
  end

  def self.quiet(name, &block)
    attr_writer(name)
  end
end

SEEN = []

class C < Base
  each_param(:path) { |n| SEEN << n }
  quiet(:level) { raise "never called" }
  p SEEN
end

c = C.new
c.level = 1
p c.path, C.instance_methods(false).sort
