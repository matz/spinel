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
