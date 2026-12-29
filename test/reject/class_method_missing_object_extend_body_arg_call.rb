# A call argument that calls code could pause the call (Fiber.yield) after
# the run-time switch is read and before the call runs, across the change:
# refused.
class Object; def blorp(*) = "obj"; end
module Q; private def blorp = 1; end
class K; def self.method_missing(n, *a) = "mm:#{n}"; end
def f = K.blorp(Fiber.yield(:paused))
fb = Fiber.new { f }
p fb.resume
class Object; extend Q; end
p fb.resume(1)
