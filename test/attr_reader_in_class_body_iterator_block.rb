# An attr_* in an iterator's block of a class body defines its methods
# only where the block runs: with no arguments the block never runs, the
# class's own def stays, and a name no def has is not there.

class Box
  def v = 99
  ARGV.each { attr_reader :v }
end
p Box.new.v

class Bag
  ARGV.each { attr_accessor :w }
  def initialize = (@w = 5)
end
b = Bag.new
p b.respond_to?(:w)
p b.respond_to?(:w=)
begin
  b.w
rescue NoMethodError => e
  p e.name
end

class Run
  def r = :own
  [1].each { attr_reader :r }
  def initialize = (@r = :ivar)
end
p Run.new.r
