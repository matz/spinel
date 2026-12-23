# Thread.handle_interrupt through a local that holds Thread and may be nil,
# or a value of several kinds: the block runs with the mask, its value is
# the call's, and a class with a class method of the name answers with it.
class Guard
  def self.handle_interrupt(mask)
    "guard #{mask.size} #{yield}"
  end
end

t = Thread
t = nil if ARGV.size > 99
t.handle_interrupt(Object => :never) { puts "ran" }

n = 0
r = t.handle_interrupt(RuntimeError => :on_blocking) { n += 5; n * 2 }
p r, n

v = [Thread, Guard][ARGV.size]
p v.handle_interrupt(Object => :immediate) { :inner }
w = [Guard, Thread][ARGV.size]
p w.handle_interrupt(Object => :never) { 7 }

s = [String, Thread][ARGV.size]
begin
  s.handle_interrupt(Object => :never) { puts "no" }
rescue NoMethodError => e
  puts e.message
end
