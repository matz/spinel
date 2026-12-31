# `A.method(:zip)` where another class of the program defines a class method zip
class A
  def self.hi = 1
end
class Walk
  def self.zip(*a) = [:walk, a]
  class << self
    def tally = :walk
  end
end
class Below < Walk; end
module Mixed
  def sum = :mixed
end
class Has
  extend Mixed
end
def try
  yield.name
rescue NameError => e
  [e.class, e.message, e.name]
end
p try { A.method(:zip) }, try { A.method(:tally) }, try { A.public_method(:zip) }
p try { Walk.method(:zip) }, try { Below.method(:zip) }, try { Below.method(:tally) }
p Below.method(:zip).call(1), Has.method(:sum).call
p try { A.method(:hi) }
