# A class body's loop over a table of tuples written as `[[..]] + BASE`, a
# place's Hash holding `TYPES.map(&:to_sym)`, while another class's loop
# reads BASE itself: each loop is one copy of the block per tuple.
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
TYPES = ['string', 'unixtime']
TP = [
  [:time_format, :string, {default: nil}],
  [:localtime, :bool, {default: true}],
]
FULL = [
  [:time_type, :enum, {default: :string, list: TYPES.map(&:to_sym)}],
] + TP
class Job
  include Configurable
  FULL.each { |name, type, opts| param(name, type, **opts) }
end
class Extract
  include Configurable
  param :time_type, :enum, list: [:float, :string], default: :float
  TP.each { |name, type, opts| param(name, type, **opts) }
end
p Job.instance_methods(false).sort, Extract.instance_methods(false).sort, Extract.proxy("Extract").params
