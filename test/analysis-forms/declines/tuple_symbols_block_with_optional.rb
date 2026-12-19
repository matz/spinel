# `TYPES.map { |x, y = (x = :changed)| x.to_sym }`: the optional's default
# runs code, so the map is no `&:to_sym`, and the loop stays as written.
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
TYPES = [:original]
FULL = [[:time_type, :enum, {list: TYPES.map { |x, y = (x = :changed)| x.to_sym }}]]
class Job
  include Configurable
  FULL.each { |name, type, opts| param(name, type, **opts) }
end
p Job.proxy("Job").params
