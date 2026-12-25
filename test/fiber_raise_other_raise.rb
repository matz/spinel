# a raise method of a class or a module no Fiber or Thread has leaves Fiber#raise and Thread#raise alone
class ThreadPool; def raise(*x) = x; end
module Un; def raise(*x) = [:un, *x]; end
class Loud < StandardError; def initialize(m = "d") = super("loud #{m}"); end
def fib = Fiber.new { begin; Fiber.yield; rescue Exception => e; [e.class, e.message, e.cause&.message]; end }.tap(&:resume)
def m(*a, &b) = fib.raise(*a, &b)
p m("oops"), m(Loud, "z"), m(Loud)
t = Thread.new { begin; sleep; rescue => e; e.message; end }
Thread.pass until t.stop?
t.raise(Loud, "m"); p t.value
p ThreadPool.new.raise(1)
def say(x, v) = (puts(x); v)
k = [Loud, 1][0]
p fib.raise(say("k", k), say("m", "q"), cause: say("c", RuntimeError.new("why")))
