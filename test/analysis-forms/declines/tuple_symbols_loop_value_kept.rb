# A loop whose value, the table, is kept (`saved = (class C; T.each { .. }; end)`)
# while the block appends to its folded `TYPES.map(&:to_sym)`: the loop stays as
# written.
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
TYPES = ['a']
T = [[:time_type, :enum, {list: TYPES.map(&:to_sym)}]]
def record(list:) = list << :extra
saved = (class C; include Configurable; T.each { |name, type, opts| param(name, type, **opts); record(**opts) }; end)
p saved
