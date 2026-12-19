# Tables of tuples in a module, read through paths by loops in two classes
# (one over `[[..]] + TP`, one over TP), and the Strings TYPES read by a
# reader elsewhere: each loop is one copy of the block per tuple.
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
module TimeMixin
  TYPES = ['string', 'unixtime', 'float', 'mixed']
  TP = [
    [:time_format, :string, {default: nil}],
    [:localtime, :bool, {default: true}],
    [:utc, :bool, {default: false}],
  ]
  FULL = [
    [:time_type, :enum, {default: :string, list: TYPES.map(&:to_sym)}],
  ] + TP
end
class Job
  include Configurable
  TimeMixin::FULL.each do |name, type, opts|
    param(name, type, **opts)
  end
end
class Extract
  include Configurable
  param :time_type, :enum, list: [:float, :unixtime, :string], default: :float
  TimeMixin::TP.each do |name, type, opts|
    param(name, type, **opts)
  end
end
p Job.instance_methods(false).sort, Extract.instance_methods(false).sort
p Job.proxy("Job").params, Extract.proxy("Extract").params
p TimeMixin::TYPES.include?("float")
