# Sends by a name the run makes, at enough places for the run-time method table, of methods the program changes as it
# runs: each send answers what is defined when it runs
module Part
  def shared = :part_1
end
class Base
  include Part
  def initialize = @slot = 5
  def one = [:base, :one]
  def two = [:base, :two]
  def three = [:base, :three]
  def four = [:base, :four]
  def above = [:base, :above]
  def mine = [:base, :mine]
  def shut = [:base, :shut]
  def gone = [:base, :gone]
end
class Low < Base
end
class Other
  def shared = :other
  def self.above = :class_above
end
def name(s) = s.downcase.to_sym
def ask
  yield
rescue NoMethodError => e
  e.class
end
def all(list)
  list.each do |o|
    p ask { o.public_send(name("SHARED")) }
    p ask { o.public_send(name("ABOVE")) }
    p ask { o.public_send(name("MINE")) }
    p ask { o.public_send(name("SHUT")) }
    p ask { o.public_send(name("GONE")) }
    p ask { o.public_send(name("RENAMED")) }
    p ask { o.public_send(name("SLOT")) }
    p ask { o.send(name("SHARED")) }
    p ask { o.send(name("ABOVE")) }
    p ask { o.send(name("MINE")) }
    p ask { o.send(name("SHUT")) }
    p ask { o.send(name("GONE")) }
    p ask { o.send(name("RENAMED")) }
    p ask { o.send(name("SLOT")) }
  end
end
list = [Base.new, Low.new, Other.new, Other]
all(list)
puts "-- a module's method again"
module Part
  def shared = :part_2
end
all(list)
puts "-- one below, one again, one private, one gone, one renamed, one read"
class Low
  def above = [:low, super]
end
class Base
  def mine = :mine_2
  private :shut
  undef_method :gone
  alias renamed one
  attr_reader :slot
end
all(list)
puts "-- a class method again"
class Other
  def self.above = :class_above_2
end
all(list)
