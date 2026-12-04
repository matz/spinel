# Monitor#synchronize returns its block's value, as Mutex#synchronize does,
# and a method whose block is a call of itself (`sync { sync { v } }`) still
# returns the innermost value; a block whose value is nil or a scalar
# returns its nil.
require "monitor"
class Store
  def initialize = (@mon = Monitor.new; @n = 4)
  def count = @mon.synchronize { @n }
  def twice = @mon.synchronize { @mon.synchronize { @n * 2 } }
  def sync = @mon.synchronize { yield }
  def run = sync { sync { :nested } }
  def maybe = @mon.synchronize { @n if @n > 9 }
  def maybe_sym = Mutex.new.synchronize { :big if @n > 9 }
end
s = Store.new
p s.count + 1, s.twice, s.run, s.maybe, s.maybe_sym
