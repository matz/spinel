# Conditional requires overriding existing or inherited methods, if/else
# choosing between two required files, and same-file case/while class reopens.
def err(e = $!) = e.is_a?(NameError) ? [e.class, e.name] : e.class

class CondOverBase
  def m = :base
  def self.cm = :base
end
class CondOverSub < CondOverBase; end
class CondOverBranch; end
class CondOverSame; end

if ARGV.size > 0
  require_relative "cond_require_override_a_lib"
else
  require_relative "cond_require_override_b_lib"
end

case ARGV.size
when 1
  class CondOverSame
    def from_case = :case
  end
end

i = 0
while i < ARGV.size
  class CondOverSame
    def from_while = :while
  end
  i += 1
end

p CondOverSub.new.m
p CondOverSub.cm
p CondOverBase.cm
p CondOverBranch.new.pick
p((CondOverSame.new.from_case rescue err))
p((CondOverSame.new.from_while rescue err))
