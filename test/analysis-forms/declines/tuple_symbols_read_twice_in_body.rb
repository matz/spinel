# A folded `TYPES.map(&:to_sym)` handed on twice in one run of the block
# (`take(**opts)` twice), where CRuby's tuple holds one Array: the loop stays
# as written.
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
TYPES = ['string']
FULL = [[:time_type, :enum, {list: TYPES.map(&:to_sym)}]]
class Job
  include Configurable
  def self.take(list:) = (list << :x; list.size)
  FULL.each { |name, type, opts| param(name, type, **opts); p [take(**opts), take(**opts)] }
end
