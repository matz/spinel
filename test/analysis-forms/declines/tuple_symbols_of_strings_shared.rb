# A tuple holding `TYPES.map(&:to_sym)`, one Array another loop reaches
# too (HEAD), which the program changes: the loop stays as written.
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
HEAD = [[:time_type, :enum, {default: :string, list: TYPES.map(&:to_sym)}]]
FULL = HEAD + [[:localtime, :bool, {default: true}]]
class Extract
  include Configurable
  HEAD.each { |name, type, opts| param(name, type, **opts) }
end
Extract.proxy("Extract").params[:time_type][1][:list] << :x
class Job
  include Configurable
  FULL.each { |name, type, opts| param(name, type, **opts) }
end
p Job.proxy("Job").params
