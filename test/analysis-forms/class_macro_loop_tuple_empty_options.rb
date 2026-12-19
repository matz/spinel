# A table of tuples whose options Hash is empty: its splat gives the macro no
# keywords, and the loop unrolls as for the other entries.
module Params
  def param(name, type = nil, **opts)
    attr_accessor(name) unless opts[:skip]
  end
end
TABLE = [
  [:format, :string, {}],
  [:local, :bool, {default: true}],
]
class C
  extend Params
  TABLE.each { |name, type, opts| param(name, type, **opts) }
end
p C.instance_methods(false).sort
