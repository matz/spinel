# As default_call_split_for_method_missing, for a method a class or a module takes from a module: its copy has defaults of its own,
# which stood under no parameter, and a pass that replaces an expression in its parent passed over them.
class Slot
  attr_reader :permit
  def initialize(permit) = @permit = permit
end

class Proxy
  def method_missing(name, *args) = "proxied #{name}"
  def respond_to_missing?(name, all = false) = true
end

module Leasing
  def put(x) = (@slots ||= [])[0] = x
  def slot = @slots[0]
  def release(permit = slot.permit, to: slot.permit) = "released #{permit} #{to}"
end

class Pool
  include Leasing
end

module Db
  extend Leasing
end

pool = Pool.new
pool.put(Slot.new("own"))
p pool.release
pool.put(Proxy.new)
p pool.release
Db.put(Slot.new("db"))
p Db.release
Db.put(Proxy.new)
p Db.release(1)

module Args
  def args(x = $*.size, y: $*.size) = [x, y]
end

class Reader
  include Args
end

p Reader.new.args
