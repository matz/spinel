# A class body loops over a constant Array of names and passes each to a
# macro its class extends: each entry is one macro call with the name.
module Params
  def param(name) = attr_accessor(name)
end

NAMES = [:format, :local]

class C
  extend Params
  NAMES.each { |n| param(n) }
end

c = C.new
c.format = "json"
p c.format, C.instance_methods(false).sort
