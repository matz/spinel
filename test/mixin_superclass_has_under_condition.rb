# `include M` or `extend M` in a class does nothing where its superclass has M
# by then, a run-time question where the superclass's own word is conditional.
module M
  def t = [:M] + (defined?(super) ? super : [])
end
YES = ARGV.empty?
NO = ARGV.size > 5

class K1; include M if YES; end
class L1 < K1; include M; end
p L1.new.t, L1.ancestors.first(3)
class K2; include M if NO; end
class L2 < K2; include M; end
p L2.new.t, L2.ancestors.first(3)

# through a class between them, and with a second condition
class J3 < K1; end
class L3 < J3; include M; end
p L3.new.t
class L4 < K1; include M if YES; end
p L4.new.t
class J5 < K1; include M if NO; end
class L5 < J5; include M; end
p L5.new.t

# the superclass's own method stays ahead of M's, its class methods' too
module N
  def u = [:N]
  def v = [:N] + super
end
class K6
  def u = [:K]
  def self.v = [:K]
  include N if YES
  extend N if YES
end
class L6 < K6
  def self.v = [:L] + super
  include N
  extend N
end
p L6.new.u, L6.v
class K7
  def u = [:K]
  def self.v = [:K]
  include N if NO
  extend N if NO
end
class L7 < K7
  def self.v = [:L] + super
  include N
  extend N
end
p L7.new.u, L7.v

# a prepend adds the module again
class L8 < K1; prepend M; end
p L8.new.t
