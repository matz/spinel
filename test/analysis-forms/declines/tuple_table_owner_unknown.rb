# A table written in a `Class.new` block, which opens no constant scope
# (its T is ::T), while a `class ::Object` body gives T a new value: the loop
# stays as written.
RESERVED = %w[@type @id].freeze
class Proxy
  def initialize(owner) = (@owner = owner; @params = {})
  def param(name, type = nil, **opts) = @params[name] = [type, opts]
  attr_reader :params
end
module Configurable
  def self.included(mod) = mod.extend(ClassMethods)
  module ClassMethods
    def proxies = (@proxies ||= {})
    def proxy(key)
      map = proxies
      map[key] = Proxy.new(key) unless map[key]
      map[key]
    end
    def param(name, type = nil, **opts)
      proxy(self.name).param(name, type, **opts)
      attr_accessor(name) unless opts[:skip_accessor] || RESERVED.include?(name.to_s)
    end
  end
end
K = Class.new do
  include Configurable
  BASE = [[:a, :string, {}]]
  T = [[:b, :string, {}]] + BASE
  class ::Object
    T = [[:changed, :string, {}]]
  end
  T.each { |name, type, opts| param(name, type, **opts) }
end
p K.instance_methods(false).sort
