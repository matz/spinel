# `x.send(:raise, K, m)` raises what K.exception(m) answers, a method of K's own
class Own < StandardError
  def self.exception(*a) = new("made #{a.size}")
end
class Plain < StandardError; end
class Value
  def exception(*a) = Plain.new("value #{a.size}")
end
class Obj; end

def try
  yield
rescue => e
  p [e.class, e.message, e.cause]
end

try { 3.send(:raise, Own, "z") }
try { 3.send(:raise, Own) }
try { nil.__send__(:raise, Own, "z") }
try { "s".send(:fail, Own, "z") }
try { Obj.new.send(:raise, Own, "z") }
try { 3.send(:raise, Own, "z", cause: ArgumentError.new("c")) }
try { 3.send(:raise, Value.new, "z") }
try { 3.send(:raise, Plain, "z") }

# a class only the run knows, and a receiver of several classes
def sent(x, k) = x.send(:raise, k, "z")
[3, "s", nil, Obj.new].each { |x| [Own, Plain].each { |k| try { sent(x, k) } } }
def own(x) = x.send(:raise, Own, "z")
thread = Thread.new do
  sleep
rescue => e
  [e.class, e.message]
end
Thread.pass until thread.stop?
[thread, 3].each { |x| try { own(x) } }
p thread.value

# the receiver, then the message, each once
def say(s, v)
  puts s
  v
end
try { say("receiver", 3).send(:raise, Own, say("message", "z")) }
