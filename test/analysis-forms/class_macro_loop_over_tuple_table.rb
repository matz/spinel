# A class body loops over a constant table of tuples, each a name, a type and
# an options Hash, and passes them to a macro of its class (`**opts` as the
# keywords): each entry is one macro call with the tuple's literals.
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

TIME_PARAMETERS = [
  [:time_format, :string, {default: nil}],
  [:localtime, :bool, {default: true}],
  [:timezone, :string, {default: nil}],
  [:hidden, :string, {skip_accessor: true}],
].freeze

class Job
  include Configurable
  TIME_PARAMETERS.each do |name, type, opts|
    param(name, type, **opts)
  end
end

j = Job.new
j.timezone = "+09:00"
p j.timezone, j.localtime
p Job.instance_methods(false).sort
p Job.proxy("Job").params
