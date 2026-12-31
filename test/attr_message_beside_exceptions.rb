# A boxed receiver's message or full_message is the attribute of that name, whatever it holds, where a class of the
# program has one beside the exceptions' own.
class K1
  attr_accessor :message
  def initialize = @message = 1
end
xs = [K1.new, 1]
x = xs[0]
p x.message
class K2
  attr_reader :message
  def initialize(m) = @message = m
end
class L2
  attr_reader :message
  def initialize(m) = @message = m
end
xs = [K2.new("a"), L2.new("b"), L2.new(3)]
xs.each { |x| p x.message }
class K3
  attr_reader :message
  def initialize(m) = @message = m
end
xs = [K3.new([1]), 1]
p xs[0].message
xs = [K3.new(nil), RuntimeError.new("e")]
p xs.map(&:message), xs.map { |x| x.message }
class K4
  attr_reader :message, :full_message, :backtrace
  def initialize = (@message = 1; @full_message = :s; @backtrace = 5)
end
xs = [K4.new, 1]
p xs[0].message, xs[0].full_message, xs[0].backtrace
puts "#{xs[0].message}"
y = xs[0].message + 1
p y
class K5
  attr_reader :message, :full_message, :detailed_message, :cause
  def initialize(m) = (@message = m; @full_message = [m]; @detailed_message = 7; @cause = :c)
end
class E5 < StandardError
  def initialize(c) = (@code = c; super("e#{c}"))
end
xs = [K5.new(5), E5.new(1), RuntimeError.new("r"), K5.new(nil)]
xs.each { |x| p x.message, (x.detailed_message rescue 0), x.cause }
puts xs.map(&:message).inspect, "#{xs[0].message}|#{xs[1].message}"
def say(e) = e.message.to_s + "!"
puts say(xs[0]), say(xs[1])
begin
  raise E5, 4
rescue => e
  puts e.message.upcase, e.full_message(highlight: false).lines.size
end
