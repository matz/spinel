# A module the top level extends makes main an instance of it, from the extend on
# and for main alone: `is_a?`, `===`, `case` and a pattern ask the run.
module M; end
module A; end
module B; include A; end
module Never; end
module Hooked
  def self.extended(base) = p([:hook, base.is_a?(Hooked)])
end
class K; include M; end
class L; extend M; end

def asks = [is_a?(M), kind_of?(M), M === self]
def pick(o)
  case o
  in A then "a"
  in M then "m"
  else "none"
  end
end
def which(o)
  case o
  when B then "b"
  when M then "m"
  else "none"
  end
end

p asks, pick(self), which(self)
2.times do |i|
  p [self, K.new, L, L.new, Object.new, 1, nil].map { |x| x.is_a?(M) }
  extend M if i == 0
end
p asks, pick(self), which(self)
p pick(Object.new), which(3)

# a module that brings another, held in a variable
extend B
x = self
p x.is_a?(A), x.is_a?(B), A === x, pick(x), which(x)
mod = B
p x.is_a?(mod), mod === x, 1.is_a?(mod), Object.new.is_a?(mod)
p [self, 1, Object.new].grep(A).size, [self, 2].any?(B)

# its class is still Object
p x.instance_of?(Object), x.instance_of?(B), x.is_a?(Object), x.is_a?(Kernel)

# an extend that does not run, and a hook, which runs after it
begin
  raise "stop"
  extend Never
rescue => e
  p e.is_a?(Never), is_a?(Never)
end
extend Hooked
p is_a?(Hooked)

# of two modules in one extend, the last is given first; where its hook raises,
# main never gets the other
module Near; end
module Far
  def self.extended(base) = puts("far: #{base.is_a?(Near)} #{base.is_a?(Far)}")
end
begin
  extend Near, Far
end
p is_a?(Near), is_a?(Far)
module Missed; end
module Raises
  def self.extended(base) = raise("no")
end
begin
  extend Missed, Raises
rescue => e
  p e.message
end
p is_a?(Missed), is_a?(Raises)
