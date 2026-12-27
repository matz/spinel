# A block forwarded through `&b` to instance_exec on a class or a value
# that ends with `next`, taken or not, answers the next value or its tail.
R = Struct.new(:x)
class << R
  alias saved []
end
class Runner
  def self.wrap(&b)
    R.instance_exec(&b)
  end

  def self.on(v, &b) = v.instance_exec(&b)
end
p Runner.wrap { case ARGV.size when 99 then next 2.5 end; R.saved(1).x }
p Runner.wrap { next 2.5 if ARGV.empty?; R.new(1).x }
p Runner.on(3) { next :small if self < 5; :big }
p Runner.on(7) { next :small if self < 5; :big }
