# instance_exec, instance_eval, class_exec and class_eval with no block, or
# with `&nil`, raise once the receiver and the arguments have run. The
# program was refused ("unsupported call"), or raised a NoMethodError naming
# the method. A class macro that runs its guard by `instance_exec(*a, &guard)`
# did not compile where one call of the macro gave no guard, though the call
# is never reached there.
class Gate
  def self.event(name, &guard)
    define_method(name) { |*a| !guard || instance_exec(*a, &guard) }
  end
  def code = 42
  event(:open)
  event(:lock) { |pin = nil| pin == code }

  def bare(*a) = instance_exec(*a)
  def bare_nil(*a) = instance_exec(*a, &nil)
  def eval_nil = instance_eval(&nil)
  def on_self = self.instance_exec(1, k: 2, &nil)
  def self.made = class_exec(1, &nil)
  def self.evaled = class_eval(&nil)
end

def report
  p yield
rescue LocalJumpError, ArgumentError, NoMethodError => e
  puts "#{e.class}: #{e.message}"
end

g = Gate.new
p g.open, g.open(1, 2), g.lock, g.lock(42)

report { g.bare(1) }
report { g.bare_nil(1, 2) }
report { g.eval_nil }
report { g.on_self }
report { Gate.made }
report { Gate.evaled }
report { Gate.module_exec }
report { Gate.module_eval(&nil) }
report { g.instance_exec(&nil) }
report { 5.instance_exec(1) }
report { "s".instance_eval }
report { [puts("receiver")].instance_exec(puts("argument"), *[1], &nil) }
report { 5.class_exec(&nil) }

# the value of a rescue, and a receiver of `&.` that is nil
v = (3.instance_exec(&nil) rescue :rescued)
p v
n = nil
p n&.instance_exec(&nil)

# `defined?` of such a call runs nothing and names a method
p defined?(n.instance_eval), defined?(g.instance_exec(1)), defined?(5.instance_eval(&nil))

# the reason is the one a yield with no block has
class Bare
  def handed(*a, &b) = instance_exec(*a, &b)
end
def reason_of
  yield
rescue LocalJumpError => e
  e.reason
end
p reason_of { Bare.new.handed(1) }
p reason_of { Bare.new.instance_exec(1) }
p reason_of { Bare.class_exec(2) }
p reason_of { String.class_exec }
p reason_of { catch(:a) }
