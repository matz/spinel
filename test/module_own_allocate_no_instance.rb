# A module's own `allocate` is an ordinary method: calling it makes no object
# of the module, so an ivar write whose self is known only at run time has no
# such class among those it may reach.
module Ledger
  module_function

  def allocate(minutes, grants) = grants.map { |g| [g, minutes / grants.size] }
end

class Counter
  attr_reader :depth

  def initialize = @depth = 0

  def walk(items)
    items.each do |item|
      @depth = item
    end
    @depth
  end
end

class Handlers
  def initialize = @kept = []
  def each(&block) = @kept << block
  def run(*args) = @kept.each { |b| context(b, args) }
  def context(block, args) = args[0].instance_exec(*args, &block)
end

p Ledger.allocate(60, [1, 2])
p Counter.new.walk([3, 4])
h = Handlers.new
h.each { |x| puts x }
h.run([1, "a"][ARGV.size])
h.run("b")

# Class#allocate still makes one, called on the class or through the class's
# own allocate.
class Blank
  attr_accessor :size

  def initialize = raise("not run")
  def grow(items) = items.each { |item| @size = item }
end

class Pooled
  attr_reader :size

  def self.allocate = super.tap { |made| made.prepare }
  def prepare = @size = 9
end

blank = Blank.allocate
blank.grow([5, 6])
p blank.size, Pooled.allocate.size
