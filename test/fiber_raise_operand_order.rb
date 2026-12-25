# Fiber#raise evaluates its operands once, in order, and makes the exception by its own initialize
def fib = Fiber.new { begin; Fiber.yield; rescue Exception => e; [e.class, e.message, e.cause]; end }.tap(&:resume)
seen = :before
begin; fib.raise(100, cause: (seen = nil)); rescue TypeError => e; p e.message; end
p seen
class E1 < StandardError; def initialize(h = nil) = (h[:changed] = 1 if h; super("e")); end
h = { data: 42 }
p fib.raise(E1, **h), h
class E2 < StandardError; def initialize(*) = (puts "init"; super("x")); end
def mark = (puts "mark"; nil)
k = E2
p fib.raise(k, cause: mark)
def mb(f, *a, &b) = (b = 42; f.raise(*a, &b))
begin; p mb(fib, "oops"); rescue TypeError => e; p e.message; end
