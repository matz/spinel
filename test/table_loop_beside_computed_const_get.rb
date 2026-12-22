# A loop over a constant's table declares its accessors though the program
# asks const_get for a name it computes: a frozen table no one changes, and
# one not frozen is left as it is where const_get's answer is only used as
# the class it is.
module Declares
  def field(name, type = nil, **opts)
    attr_accessor(name)
    fields << [name, type, opts]
  end
  def fields = @fields ||= []
end

class Point
  def self.build(x) = [:point, x]
end

def pick(name)
  klass = begin
    Object.const_get(name)
  rescue NameError => e
    raise ArgumentError, "no #{e.name}"
  end
  return nil unless klass.is_a?(Class) && !klass.nil?
  return String.make_of(klass, 3) if klass.respond_to?(:make)
  klass.respond_to?(:build) ? klass.build(1) : klass.new
end

class String
  def self.make_of(k, n) = k.make(n)
end

class Rows
  extend Declares
  TABLE = [[:host, :string, {default: "h"}], [:port, :integer, {default: 1}]]
  TABLE.each { |name, type, opts| field(name, type, **opts) }
end

class Names
  extend Declares
  LIST = [:left, :right]
  LIST.each { |name| field(name) }
end

r = Rows.new
r.port = 80
p r.port, r.host, Rows.fields
n = Names.new
n.left = :l
p n.left, n.respond_to?(:right), Names.fields

p pick([:Point, :Rows][ARGV.size])
begin
  pick([:Missing, :Rows][ARGV.size])
rescue ArgumentError => e
  p e.message
end
