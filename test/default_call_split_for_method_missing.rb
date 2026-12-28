# A parameter's default whose call some class of the receiver takes to method_missing: the call is split into a held receiver and
# its arms, and a call that leaves the parameter out evaluates the whole, not the arm alone.
class Slot
  attr_reader :permit
  def initialize(permit) = @permit = permit
end

class Proxy
  def method_missing(name, *args) = "proxied #{name}"
  def respond_to_missing?(name, all = false) = true
end

module Db
  @slots = [Slot.new("own")]
  def self.put(x) = @slots[0] = x
  def self.slot = @slots[0]
  def self.release(permit = slot.permit) = "released #{permit}"
  def self.both(n, permit = slot.permit, to: slot.permit) = "#{n} #{permit} #{to}"
end

class Pool
  def initialize(x) = @slots = [x]
  def put(x) = @slots[0] = x
  def slot = @slots[0]
  def release(permit = slot.permit) = "released #{permit}"
  def run = release
end

p Db.release, Db.release("given")
p Db.both(1), Db.both(1, "a"), Db.both(1, to: "b")
Db.put(Proxy.new)
p Db.release, Db.both(2)

pool = Pool.new(Slot.new("pool"))
p pool.release, pool.run
pool.put(Proxy.new)
p pool.release, pool.run
