# An if in a class body whose condition is a constant filled by a fixed test
# (an engine check, defined?, a literal) keeps only the arm the test takes:
# the methods of the other one are never defined.
module Cfg
  FAST = RUBY_ENGINE == "truffleruby"
  LEVEL = 3
  OFF = false
  ANY = FAST || !OFF
end
module Cfg
  class A
    if FAST
      def a = :fast
      alias_method :b, :a
    else
      def a = :slow
      alias_method :c, :a
    end
    unless Cfg::ANY
      attr_reader :x
    end
    if OFF
      attr_accessor :y
    elsif LEVEL
      attr_accessor :z
    end
    if ANY && !FAST
      def both = 1
    end
  end
end
a = Cfg::A.new
p a.a, a.c, a.respond_to?(:b), a.respond_to?(:x), a.respond_to?(:y), a.respond_to?(:z), a.both
p Cfg::A.instance_methods(false).sort
class LateB
  begin
    if LATE then def m = 1 end
  rescue NameError => e
    p e.message
  end
end
LATE = true
p LateB.new.respond_to?(:m)
