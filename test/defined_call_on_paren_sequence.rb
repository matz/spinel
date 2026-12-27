# defined? of a call on a parenthesised statement sequence runs the sequence
# and looks the method up on its value, as on a plain receiver. A sequence
# whose value cannot be made answers nil.
class Loud
  def shout! = "s"
  def self.mk = new
  def self.with(*) = new
end
def pass(*) = 1
p defined?((Object.new; Missing.new).shout!)
p defined?((Object.new; Loud.new).shout!)
p defined?((Object.new; Loud.new).nope)
p defined?((Object.new; Loud).mk)
p defined?((Object.new; Loud).nope)
p defined?((Object.new; Loud).mk.shout!)
p defined?((Object.new; Loud).mk.nope)
p defined?((Object.new; Loud.new)&.shout!)
p defined?(begin; Object.new; Loud.new; end.shout!)
p defined?(begin; Object.new; Missing.new; end.shout!)
p defined?((Object.new; Loud).with((Object.new; Missing.new)).shout!)

# the statements run once
x = 3
p defined?((x += 1; Loud.new).shout!), x
p defined?(((x += 1; Loud.new)).nope), x
p defined?((puts "run"; Missing.new).shout!)

# as an argument, asked as it is written
p defined?(pass((Object.new; Loud.new).shout!))
p defined?(pass((Object.new; Missing.new).shout!))
p defined?(pass(zork((Object.new; 5))))

# the whole sequence is an expression, and is not run
p defined?((puts "no"; Missing.new))
puts "undefined" unless defined?((Object.new; Missing.new).shout!)
