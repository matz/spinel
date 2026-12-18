$stderr = $stdout
def f; Kernel.warn("k", uplevel: 0); send(:warn, "s", uplevel: 0); method(:warn).call("m", uplevel: 0); end
f
def g; [1].each { warn("blk", uplevel: 0) }; [1].each { warn("blk1", uplevel: 1) }; end
g
class C; def m = warn("cm", uplevel: 1); end
C.new.m
warn("top1", uplevel: 1)
module Warning
  def self.warn(msg) = print("W1[#{msg.inspect}]\n")
end
warn("one", category: :experimental)
warn("two", category: :deprecated)
warn("three")
def h(**kw) = warn("kw", **kw)
h(uplevel: 0)
h(category: :experimental)
begin; warn("x", bogus: 1); rescue ArgumentError => e; puts e.message; end
begin; warn("x", category: 5); rescue Exception => e; puts "#{e.class}: #{e.message}"; end
