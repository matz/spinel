# A block handed on to instance_exec(x, &b), whose Integer or Float
# parameter the block may set to nil.
class Mix
  def fire(x, &b) = instance_exec(x, &b)
  def fire2(x, &b) = instance_exec(x, 7, &b)
  def fire1(x, &b) = instance_exec(x, &b)
  def fire3(x, &b) = instance_exec(x, 2.5, &b)
end
Mix.new.fire(3) { |a| a = nil if ARGV.size > 99; p a }
Mix.new.fire2(3) { |a, c| c = nil if ARGV.size > 99; p a + c }
Mix.new.fire1(4) { |a, c| p a; p c; c = 5 if c.nil?; p c }
Mix.new.fire3(1) { |a, f| f = nil if ARGV.size > 99; p f; a = nil; p a }
Mix.new.fire(3) { a = nil if ARGV.size > 99; p _1 }
