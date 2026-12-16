# A class-body macro passes a computed name to attr_accessor after a call
# on what another class method answers; a call of that method with the
# `name` of a value that may be a builtin answers a String or a Symbol, not
# the value, so the macro still folds.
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

    def all_params = [self].map { |k| k.proxy(k.name).params }
  end
end

class Job
  include Configurable
  param :path, :string, default: "/tmp"
  param :count, :integer
  param :@type
  param :hidden, skip_accessor: true
end

j = Job.new
j.path = "/var"
j.count = 3
p j.path, j.count
p Job.instance_methods(false).sort
p Job.all_params
