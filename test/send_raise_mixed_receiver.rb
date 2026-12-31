# x.send(:raise, ...) where x holds values of several classes: a Thread or a Fiber takes its own raise, and any other
# value Kernel's
class Plain; end
class Owns
  def raise(*a) = [:own, a]
end
class Blank < BasicObject; end
class MyErr < StandardError
  attr_reader :n
  def initialize(a = "none", n = 2)
    super("my #{a}")
    @n = n
  end
end

def try
  p yield
rescue MyErr => e
  puts "#{e.class} #{e.message} #{e.n}"
rescue => e
  puts "#{e.class} #{e.message} #{e.cause.inspect}"
end

def say(s, v)
  puts s
  v
end

def forms(x)
  try { x.send(:raise) }
  try { x.send(:raise, "text") }
  try { x.send(:raise, KeyError) }
  try { x.send(:raise, KeyError, "k") }
  try { x.__send__(:raise, KeyError, "k", ["here:1"]) }
  try { x.send("raise", MyErr) }
  try { x.send(:raise, MyErr, "z") }
  try { x.send(:raise, MyErr.new("q", 3)) }
  try { x.send(:raise, KeyError, "k", cause: ArgumentError.new("c")) }
  try { x.send(:raise, [KeyError, IndexError][x ? 0 : 1], "picked") }
  try { x.send(:raise, KeyError, [1, 2].map { |i| i * 2 }.join("-")) }
  try { x.send(:raise, 3) }
end

[Plain.new, 3, "s", nil, [1]].each { |x| forms(x) }
[Owns.new, 3].each { |x| try { x.send(:raise, KeyError, "k") } }
[3, "s"].each { |x| try { x.public_send(:raise, KeyError, "k") } }
[3, Blank.new].each do |x|
  x.__send__(:raise, KeyError, "k")
rescue NoMethodError
  puts "no method"
rescue KeyError => e
  puts e.message
end

# the receiver, then the arguments, each once
[3, "s"].each { |x| try { say("receiver", x).send(:raise, say("class", KeyError), say("message", "m")) } }

# the value of a method, and a statement
def last(x) = x.send(:raise, KeyError, "last")
def statement(x)
  x.send(:raise, KeyError, "statement") if x
  :after
end
[3, nil].each do |x|
  try { last(x) }
  try { statement(x) }
end

# a Fiber and a Thread
fiber = Fiber.new do
  Fiber.yield 1
rescue KeyError => e
  puts "in the fiber: #{e.message}"
  :answer
end
fiber.resume
[fiber, 3].each { |x| try { x.send(:raise, KeyError, "f") } }
thread = Thread.new do
  sleep
rescue KeyError => e
  "in the thread: #{e.message}"
end
Thread.pass until thread.stop?
[thread, 3].each do |x|
  try { x.send(:raise, KeyError, "t") }
  puts thread.value
end
