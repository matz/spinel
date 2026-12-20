# A class body's loop over a table of tuples whose Hash holds an Array or a
# Hash literal, read by two classes' loops (one through `[..] + TP`): each
# copy reads the one object the tuple holds, as CRuby's loops hand it on.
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
  [:fallbacks, :array, {default: []}],
  [:keys, :hash, {default: {a: 1}, skip_accessor: true}],
]
FULL = [
  [:time_type, :enum, {default: :string}],
] + TP
class Job
  include Configurable
  FULL.each do |name, type, opts|
    param(name, type, **opts)
  end
end
class Extract
  include Configurable
  TP.each do |name, type, opts|
    param(name, type, **opts)
  end
end
job = Job.proxy("Job").params
ext = Extract.proxy("Extract").params
job[:fallbacks][1][:default] << :x
job[:keys][1][:default][:b] = 2
p Job.instance_methods(false).sort, Extract.instance_methods(false).sort, ext
p job[:fallbacks][1][:default].equal?(ext[:fallbacks][1][:default]), job[:keys][1][:default].equal?(ext[:keys][1][:default])
