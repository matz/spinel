# A `prepend Plus` inside an `if` in Array's body puts a `+` ahead of
# Array's: the loop stays as written.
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
module Plus
  def +(o) = [[:other, :string, {}]]
end
class Array
  if true
    prepend Plus
  end
end
TP = [[:time_format, :string, {default: nil}]]
FULL = [[:time_type, :enum, {default: :string}]] + TP
class Job
  include Configurable
  FULL.each { |name, type, opts| param(name, type, **opts) }
end
p Job.instance_methods(false).sort
