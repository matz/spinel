# A block a stored Proc may hold, run by instance_exec on a receiver of a
# known class: its ivar writes land on that receiver's class alone.
class Record
  def initialize(n) = (@n = n)
  def n = @n
end

class Unrelated
  def initialize = (@u = 1)
  def u = @u
end

class Invoker
  def initialize(record, callback)
    @record = record
    @callback = callback
  end

  def record = @record

  def run = record.instance_exec(&@callback)
end

callbacks = { after: proc { @seen = @n * 2 }, name: :plain }
cb = callbacks[:after]
r = Record.new(21)
Invoker.new(r, cb).run if cb.is_a?(Proc)
p r.instance_variable_get(:@seen)
p r.instance_variables
u = Unrelated.new
p u.instance_variables
p u.u

# A block made in a method of Object's or of a module runs on whatever object
# the method ran on, which no parent chain bounds: the maker's write lands.
class Object
  def make_marker = proc { @marked = :yes }
end

module Tagger
  def make_tag = proc { @tag = :t }
end

class Box
  include Tagger
  def initialize = (@b = 1)
end

box = Box.new
marker = box.make_marker
marker.call
tag = box.make_tag
tag.call
Invoker.new(Record.new(1), marker).run
Invoker.new(Record.new(2), tag).run
p box.instance_variables

# A block made in another class's method runs on the receiver too: the write
# lands on the Record, which the walk from the maker's class alone missed.
class Holder
  def make = proc { @held = :holder }
end

held = Record.new(3)
Invoker.new(held, Holder.new.make).run
p held.instance_variables
