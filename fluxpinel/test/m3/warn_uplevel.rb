$stderr = $stdout
def t; yield; rescue Exception => e; puts "#{e.class}: #{e.message}"; end
def f = warn("hi", uplevel: 0)
f
def g = warn("a", "b", uplevel: 1)
g
warn("c", category: :deprecated)
warn("d", category: :experimental)
warn("e", category: :performance)
t { warn("x", uplevel: -1) }
t { warn("x", uplevel: 50) }
t { warn("x", uplevel: nil) }
t { warn("x", category: :bogus) }
t { warn("x", category: "deprecated") }
t { warn("x", uplevel: "a") }
t { warn("x", uplevel: 0.5) }
t { warn("x", category: nil) }
t { warn }
t { warn(nil) }
t { warn([]) }
t { warn("a\n", "b") }
t { warn(["p", "q"], uplevel: 0) }
t { warn("m", uplevel: 0) }
def h = yield
t { h { warn("blk", uplevel: 1) } }
$VERBOSE = nil
warn("silent"); warn("silent", uplevel: 0)
$VERBOSE = false
warn("v false")
$VERBOSE = true
module Warning
  def self.warn(msg, category: nil) = print("W[#{msg.inspect},#{category.inspect}]")
end
warn("ov"); warn("ov2", uplevel: 0); warn("ov3", category: :experimental); warn("ov4", category: :deprecated)
Warning[:deprecated] = true
warn("ov5", category: :deprecated)
warn("a", "b")
