# A name read out of a table of Symbols is one of those, whatever else the
# program appends or stores: `buffer << "$" << "#{n}"` writes into buffer, and
# nothing into a frozen table.
module Dump
  module_function

  TYPES = { String => :dump_string, Symbol => :dump_symbol, Integer => :dump_numeric }.freeze
  METHODS = [:dump_string, :dump_symbol].freeze
  LINES = ["0\n", "1\n"].freeze

  def dump_any(object, buffer)
    method = TYPES.fetch(object.class) { |k| raise TypeError, "no dump of #{k}" }
    send(method, object, buffer)
  end

  def dump_at(index, object)
    name = METHODS.fetch(index)
    send(name, object, +"")
  end

  def dump_at_default(index, object)
    name = METHODS.fetch(index, :dump_string)
    send(name, object, +"")
  end

  def dump_numeric(numeric, buffer)
    dump_string(numeric.to_s, buffer)
  end

  def dump_string(string, buffer)
    size = string.bytesize
    buffer << "$" << (LINES[size] || "#{size}\n") << string
  end

  def dump_symbol(symbol, buffer)
    dump_string(symbol.to_s, buffer)
  end
end

p Dump.dump_any("a", +"")
p Dump.dump_any(:abc, +"")
p Dump.dump_any(1234, +"-")
p Dump.dump_at(1, :xyz)
p Dump.dump_at_default(9, "ok")
begin
  Dump.dump_any(1.5, +"")
rescue TypeError => e
  p e.message
end

# A table that is not frozen takes the names a chain of appends stores.
class Hooks
  def initialize
    @list = [:on_open]
    @log = +""
  end

  def add(*events)
    events.each { |e| @list << :"on_#{e}" << :on_done }
    self
  end

  def on_open = @log << "open "
  def on_data = @log << "data "
  def on_done = @log << "done "

  def run(i)
    name = @list[i]
    send(name)
  end

  def names = @list
end
hooks = Hooks.new.add("data", "open")
p hooks.names
hooks.names.each_index { |i| hooks.run(i) }
p hooks.run(1)

# Fallbacks on fetch and constants rewritten or shadowed keep computed-name
# dispatch even beside the chained interpolated append above.
class Target
  def foo = :got_foo
  def bar = :got_bar
end

T_FETCH = [:foo].freeze
T_MASGN = [:foo].freeze
T_MASGN, _ignored_masgn = ["rab".reverse], nil
T_PATH_AND = [:foo].freeze
Object::T_PATH_AND &&= ["rab".reverse]

module PathTable
  T_P = [:foo].freeze
end
PathTable::T_P, _ignored_path = ["rab".reverse], nil

T_SHADOW = [:foo].freeze
module ShadowTable
  T_SHADOW = ["rab".reverse]
  def self.call(target) = target.send(T_SHADOW.first)
end

T_CLASS = [:foo].freeze
module ClassTable
  class T_CLASS
    def self.first = "rab".reverse
  end
end

target = Target.new
p target.send(T_FETCH.fetch(9) { "rab".reverse })
p target.send(T_FETCH.fetch(9, "rab".reverse))
p target.send(T_MASGN.first)
p target.send(T_PATH_AND.first)
p target.send(PathTable::T_P.first)
p ShadowTable.call(target)
p target.send(ClassTable::T_CLASS.first)
