# `Holder::D = C` makes `class Holder::D` a body of C, whose `T = [[..]]`
# gives C::T a new value ahead of the loop: the loop stays as written.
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
module Holder; end
class C
  include Configurable
  BASE = [[:a, :string, {}]]
  T = [[:b, :string, {}]] + BASE
end
Holder::D = C
class Holder::D
  T = [[:replacement, :string, {}]]
end
class C
  T.each { |name, type, opts| param(name, type, **opts) }
end
p C.instance_methods(false).sort
