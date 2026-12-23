# The third argument of raise, fail, Thread#raise and Fiber#raise
class Oops < StandardError; end

def show
  yield
rescue Exception => e
  p [e.class, e.message, e.backtrace], e.cause
end

def kind
  yield
rescue Exception => e
  p e.class, e.message
end

show { raise Oops, "a", ["z:1", "y:2"] }
show { raise Oops, "a", "z:1" }
show { raise Oops, "a", [] }
show { raise Oops, nil, ["z:1"] }
show { fail Oops, "a", ["z:1"] }
show { Kernel.raise Oops, "a", ["z:1"] }
show { send(:raise, Oops, "a", ["z:1"]) }
show { raise Oops, "a", ["z:1"], cause: KeyError.new("k") }
begin
  raise Oops, "a", caller_locations(0)
rescue Oops => e
  p e.backtrace.size, e.backtrace[0][/:\d+:in .*/]
end

# nil is no backtrace, so the raise sets its own
begin
  raise Oops, "a", nil
rescue Oops => e
  p e.backtrace.size, e.backtrace[0][/:\d+:in .*/]
end

# an object: the message and the backtrace are of a copy
o = Oops.new("old")
o.set_backtrace(["old:1"])
show { raise o, "new", ["z:1"] }
p o.message, o.backtrace
show { raise o, "new" }
begin
  raise o, "new", nil
rescue Oops => e
  p e.equal?(o), e.backtrace.size
end
begin
  raise o
rescue Oops => e
  p e.equal?(o), e.backtrace
end

# the ivars go to the copy
o.instance_variable_set(:@a, 1)
begin
  raise o, "new", ["z:1"]
rescue Oops => e
  p e.instance_variable_get(:@a)
end

# a set_backtrace of the program
class Loud < StandardError
  def set_backtrace(bt)
    p bt
    super
  end
end
show { raise Loud, "a", ["z:1"] }

# what is refused
kind { raise Oops, "a", 5 }
kind { raise Oops, "a", [1] }
kind { raise Oops, "a", ["z:1"], 4 }
kind { raise "text", "a", ["z:1"] }
kind { raise 5, "a", ["z:1"] }

# a Thread and a Fiber
show do
  Thread.new do
    Thread.current.report_on_exception = false
    raise Oops, "a", ["z:1"]
  end.join
end
q = Queue.new
t = Thread.new do
  Thread.current.report_on_exception = false
  q << 1
  sleep
end
q.pop
t.raise(Oops, "a", ["z:1"])
show { t.join }
f = Fiber.new { Fiber.yield }
f.resume
show { f.raise(Oops, "a", ["z:1"]) }
f = Fiber.new { Fiber.yield }
f.resume
show { f.raise(o, "new", ["z:1"]) }
p o.message
