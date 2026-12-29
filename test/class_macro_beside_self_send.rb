# Class bodies' macros beside a send of a computed name on self: the send runs
# an instance's method, never the macro.
class Guard
  DEFAULTS = { react: :default_react, code: 403 }.freeze
  attr_reader :options
  def self.default_options(o)
    define_method(:default_options) { super().merge(o) }
  end
  def self.default_react(name)
    alias_method(:default_react, name)
  end
  def default_options = DEFAULTS
  def initialize(o = {}) = @options = default_options.merge(o)
  def react(n) = send(options[:react], n)
  def deny(n) = [options[:code], n]
  def drop(n) = [0, n]
  alias default_react deny
end
class Soft < Guard
  default_options({ limit: 3 })
  default_react :drop
end
class Teapot < Soft
  default_options({ code: 418 })
  default_react :deny
end
[Guard, Soft, Teapot].each do |k|
  g = k.new
  p g.options, g.react(1)
end
p Soft.new({ react: :deny }).react(2)

# a Method of a computed name on self
class Table
  def self.column(name, v)
    define_method(name) { v }
  end
  def read(n) = method(n).call
end
class Users < Table
  column :id, 7
  column :kind, "user"
end
p Users.new.read(:id), Users.new.read(:kind)
