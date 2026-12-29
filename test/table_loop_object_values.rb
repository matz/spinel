# A class body's loop over a constant Hash defines a method per entry, where
# some values are Arrays, Hashes or other objects: each method reads the one
# object the table holds.
class Options
  DEFAULTS = { tabstop: 8, number: false, path: %w[. lib], colors: { fg: "white" }, width: 40 + 2 }.freeze
  DEFAULTS.each do |name, default|
    define_method(name) { @values.fetch(name, default) }
    define_method(:"#{name}=") { |v| @values[name] = v }
    define_method(:"#{name}_default?") { @values.fetch(name, default) == default }
  end

  def initialize = @values = {}
  def to_h = DEFAULTS.keys.to_h { |k| [k, send(k)] }
end

o = Options.new
p o.to_h
o.path = ["src"]
o.tabstop = 4
p o.path, o.tabstop, o.colors, o.width, o.path_default?, o.colors_default?
p Options.new.path.equal?(Options::DEFAULTS[:path])

# the object is shared: a change through one method shows in the table
class Shared
  LISTS = { a: [1], b: [] }
  LISTS.each_pair do |name, list|
    define_method(name) { list }
    define_method("add_#{name}") { |x| list << x; self }
  end
  def self.all = LISTS.values
end
Shared.new.add_a(2).add_b("x")
p Shared.new.a, Shared.new.b, Shared.all

# values read by calls, through each_value, and under keys that are no Symbol
class Rules
  CHECKS = { "short" => ->(s) { s.size < 4 }, "digits" => ->(s) { s.match?(/\A\d+\z/) } }.freeze
  CHECKS.each { |name, check| define_method("#{name}?") { |s| check.call(s) } }
  KINDS = { 1 => [:one, "uno"], 2 => [:two, "dos"] }.freeze
  KINDS.each { |n, names| define_method("kind#{n}") { names.last * n } }
end
r = Rules.new
p r.short?("abc"), r.short?("abcd"), r.digits?("12"), r.digits?("x"), r.kind1, r.kind2

# a later constant of the same name in another class is not this one
class Other
  DEFAULTS = { path: [:other] }.freeze
  DEFAULTS.each { |name, v| define_method(name) { v } }
end
p Other.new.path, Options.new.path
