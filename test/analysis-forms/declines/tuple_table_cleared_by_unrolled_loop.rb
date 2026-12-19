# An earlier class's loop, unrolled in the same round, clears a table `+`
# reads (`T.clear` in its copies): the loop stays as written.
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
T = [[:time_format, :string, {default: nil}]]
FULL = [[:time_type, :enum, {default: :string}]] + T
U = %i[noop]
class A
  U.each { |n| define_method(n) { 1 }; T.clear }
end
class Job
  include Configurable
  FULL.each { |name, type, opts| param(name, type, **opts) }
end
p Job.instance_methods(false).sort
