# `v || raise(...)` answers v: the right side gives no value, so the method
# keeps the type of its left side.
class At
  def at(a, v) = a.index(v) || raise("no")
end
class Named
  def at(h, k) = h[k] || (raise KeyError, k)
end
class Conn
  def initialize(n) = @n = n
  attr_reader :n
end
class Pool
  def initialize = @conn = nil
  def open(n) = @conn = Conn.new(n)
  def conn = @conn || raise("not connected")
end
class Chain
  def at(a, v) = a.index(v) || a.index(0) || raise("none")
end
# (a `raise` of the class's own answers a value)
class Own
  def raise(message) = message
  def at(a, v) = a.index(v) || raise("no")
end
p At.new.at([1, 2], 2), Named.new.at({ "a" => "b" }, "a"), Chain.new.at([1, 2], 1)
pool = Pool.new
pool.open(3)
p pool.conn.n
p Own.new.at([1, 2], 3)
