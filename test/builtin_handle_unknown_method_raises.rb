# A method no class of the receiver has raises NoMethodError when the call
# runs, on the builtin handle kinds too, so a `rescue` around it can catch it.
def miss
  yield
rescue NoMethodError => e
  puts e.message.sub(/0x\h+/, "X")
end

miss { Fiber.new { }.tag }
miss { Thread.new { }.tag }
miss { Queue.new.tag }
miss { SizedQueue.new(1).tag }
miss { Mutex.new.tag }
miss { ConditionVariable.new.tag }
miss { proc { }.tag }
miss { ->(x) { }.tag(1, 2) }
miss { Random.new(1).tag }
miss { $stdout.tag }
miss { Dir.new(".").tag }
miss { "a".match(/a/).tag }
miss { (10**30).tag }
miss { (Time.at(0)..Time.at(1)).tag }
f = Fiber.new { }
p((f.tag rescue [$!.class, $!.name, $!.receiver.equal?(f)]))
p Fiber.new { 1 }.tag { } rescue puts "with a block: #{$!.class}"

# A reopening's own method still answers.
class Fiber
  def label = "a fiber"
end
puts Fiber.new { }.label
