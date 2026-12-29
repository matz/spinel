# A class body's loop over a constant Hash with Array, Hash and other values
# that hands each entry to a class method, or to attr_accessor: the methods
# made read the one object the table holds.
class Base
  def self.registry = (@registry ||= {})

  def self.option(name, default, **meta)
    registry[name] = [default, meta]
    define_method(name) { (@o ||= {}).fetch(name) { default } }
    define_method("#{name}=") { |v| (@o ||= {})[name] = v }
  end
end

class Conf < Base
  DEFAULTS = { size: 4, path: %w[a b], map: { x: 1 }, on: true, up: ->(s) { s.upcase } }.freeze
  DEFAULTS.each { |k, v| option(k, v) }
  option :last, nil, doc: "z"
end
c = Conf.new
p c.size, c.path, c.map, c.on, c.up.call("q"), c.last
c.path = 3
p c.path, Conf.new.path
p Conf.registry.keys, Conf.registry[:path], Conf.registry[:last]
p Conf.registry[:path][0].equal?(Conf::DEFAULTS[:path]), Conf.new.map.equal?(Conf::DEFAULTS[:map])

# the class method changes the object a frozen table holds, and the table shows it
class Filled
  def self.opt(n, list)
    list << n
    define_method(n) { list }
  end
  T = { a: [1], b: [] }.freeze
  T.each_pair { |k, v| opt(k, v) }
end
p Filled.new.a, Filled.new.b, Filled::T

# by keyword, through a module's method
module Opts
  def opt(n, default:, tag: nil)
    define_method(n) { default }
    define_method("#{n}_tag") { tag }
  end
end
class Kw
  extend Opts
  T = { a: [1], b: { c: 1 } }.freeze
  T.each { |k, v| opt(k, default: v, tag: v) }
end
p Kw.new.a, Kw.new.a_tag, Kw.new.b, Kw.new.b.equal?(Kw.new.b_tag)

class Attrs
  T = { a: [1, 2], b: {} }.freeze
  T.each { |k, v| attr_accessor k }
  def initialize = T.each { |k, v| send("#{k}=", v.dup) }
end
x = Attrs.new
x.a << 3
p x.a, x.b, Attrs::T

# a local of the class body keeps its own value, whatever the class method's parameter is named
class Outer
  def self.opt(n, v)
    (@reg ||= {})[n] = v
    define_method(n) { v }
  end
  v = [0]
  T = { a: [1], b: [2] }.freeze
  T.each { |n, w| opt(n, w) }
  v << 5
  p v, @reg
end
p Outer.new.a, Outer.new.b
