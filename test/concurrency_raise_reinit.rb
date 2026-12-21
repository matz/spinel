# Fiber#raise and Thread#raise with a message, from a rescue, run a reopened RuntimeError#initialize
class RuntimeError
  def initialize(m = "d") = super("pre: #{m}")
end

f = Fiber.new { begin; Fiber.yield; rescue => e; p e.message; end }
f.resume
begin; raise "x"; rescue => r; p r.message; f.raise("message"); end

t = Thread.new { Thread.current.report_on_exception = false; sleep }
Thread.pass until t.status == "sleep"
begin; raise "y"; rescue; t.raise("threaded"); end
begin; t.join; rescue => e; p e.message, e.cause.message; end
