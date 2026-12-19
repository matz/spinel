# `Mutator.new + T` calls the program's `+`, which changes T: the loop over
# T stays as written.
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
class Mutator
  def +(o) = (o[0][0] = :changed; [])
end
T = [[:original, :string, {}]]
SIDE = Mutator.new + T
class Job
  include Configurable
  T.each { |name, type, opts| param(name, type, **opts) }
end
p Job.instance_methods(false).sort
