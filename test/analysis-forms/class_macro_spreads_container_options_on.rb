# A class-body macro hands its options on to a statement left as written
# (`proxy(self.name).param(name, type, **opts)`), and the options hold an
# Array or a Hash: the callee gets a copy of the options, so the guard after
# it (`opts[:skip_accessor]`) still reads the entries the call gave.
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

class Job
  include Configurable
  param :time_type, :enum, default: :string, list: [:string, :unixtime]
  param :format, :hash, default: {}, keys: {k: 1}
  param :@type, :string, list: [:x]
  param :hidden, :string, skip_accessor: true, list: [:y]
end

j = Job.new
j.time_type = :unixtime
p j.time_type
p Job.instance_methods(false).sort
p Job.proxy("Job").params
