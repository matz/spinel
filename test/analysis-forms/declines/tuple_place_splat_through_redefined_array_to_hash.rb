# The program defines Array#to_hash again, which `**args` of an Array place
# calls on the place itself: the loops stay as written.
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
class Array
  def to_hash = (self << :x; {})
end
TP = [[:a, :string, [:p]]]
FULL = [[:b, :string, [:q]]] + TP
class Extract
  include Configurable
  TP.each { |name, type, args| param(name, type, **args) }
end
class Job
  include Configurable
  FULL.each { |name, type, args| param(name, type, list: [*args]) }
end
p Job.proxy("Job").params
