# A loop over a constant's table declares its accessors though the program
# walks constants by computed names, as a time zone library does: the walk's
# block hands each one to Array#each, which throws it away, and the method it
# asks the last for only answers an instance variable. A NoMethodError made
# with a receiver reads none, and a method_missing that passes its own name on
# asks for no name but the ones called.
require 'set'
module Declares
  def field(name) = attr_accessor(name)
end

module Zones
  module Zoned
    def zone(name) = @zone = name
    def get = @zone
  end
  module Asia
    module Tokyo
      extend Zoned
      zone "Asia/Tokyo"
    end
  end
  module Etc
    module UTC
      extend Zoned
      zone "UTC"
    end
  end
end

def find(id)
  parts = id.gsub("-", "__m__").gsub("+", "__p__").split("/")
  at = Zones
  parts.each { |part| at = at.const_get(part) }
  at.get
rescue NameError
  "none"
end

class Paths
  def self.split(x) = [x]
end

module Headers
  def each_header = yield(:host)
  alias each each_header
end

class Req
  include Headers
end

class Stamp
  def initialize(sec) = @sec = sec
  def method_missing(name, *args, &block)
    @sec.send(name, *args, &block)
  end
  def self.known?(name)
    case name
    when :method_missing, :inspect then true
    else false
    end
  end
end

def strict(x)
  raise NoMethodError.new("no to_h for #{x.class}", :to_h, receiver: x)
rescue NoMethodError => e
  e.message
end

class Grown
  extend Declares
  LIST = [:up, :down]
  LIST.each { |name| field(name) }
end

g = Grown.new
g.up = 1
p g.up, g.respond_to?(:down), g.respond_to?(:left)
p find("Asia/Tokyo"), find("Etc/UTC"), find("Etc/Nowhere")
p Stamp.new(40) + 2, Stamp.known?(:inspect)
p strict(3), Paths.split("a/b"), Set.new([1, 1]).size
Req.new.each { |h| p h }
