# A top-level include that may not run (under a condition, in a loop's
# block, or not at all) gives Object the module only where it runs.
module Helpers
  def helped = :helped
  K = 7
end
include Helpers if ARGV.size < 99
class Foo; end
p Foo.new.helped
p Object.include?(Helpers)
p K

module Never
  def never = :never
end
include Never if ARGV.size > 99
p((Foo.new.never rescue :none))
p Object.include?(Never)

module Looped
  def looped = :looped
end
[1, 2].each { include Looped }
p 5.looped

module Late
  def late = :late
end
if ARGV.size > 99
  class Object; include Late; end
end
p((Foo.new.late rescue :none))
p Object.include?(Late)
