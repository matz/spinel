# Another loop's value, the table itself, is kept (`$t = TP.each { .. }`)
# and changed later: the loop stays as written.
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
TP = [
  [:time_format, :string, {default: nil}],
]
FULL = [[:time_type, :enum, {default: :string}]] + TP
class Extract
  include Configurable
  $t = TP.each { |name, type, opts| param(name, type, **opts) }
end
$t[0][2][:default] = 7
class Job
  include Configurable
  FULL.each { |name, type, opts| param(name, type, **opts) }
end
p Job.proxy("Job").params
