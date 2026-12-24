# A reopened core class's `def self.new` under a condition: where it ran,
# it answers; where it did not, Thread.new is the builtin's, an alias of it
# too, block and all; a nil block argument is no block
class Thread
  def self.new = :own_new if ARGV.size > 99
end
class << Thread
  alias_method :start, :new
end
begin
  p Thread.new
rescue ThreadError => e
  p e.message
end
begin
  p Thread.start
rescue ThreadError => e
  p e.message
end
p Thread.start { 5 }.value
p Thread.new { 6 }.value
class Fiber
  def self.new = :own_fiber if ARGV.empty?
end
p Fiber.new
pr = nil
begin
  Thread.new(&pr)
rescue ThreadError => e
  p e.message
end
pr = proc { 3 } if ARGV.empty?
p Thread.new(&pr).value
