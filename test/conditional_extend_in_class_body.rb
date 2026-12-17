# An extend of a module of the program under a run-time condition in a class or module body brings the
# module's methods to the class where it runs, and not where it does not.
module Macros
  def hi = 1
  def twice(x) = x * 2
end
class Row
  extend Macros if ARGV.size < 100
  p hi
end
p Row.hi, Row.twice(4)
class Col
  extend Macros if ARGV.size > 100
end
p((Col.hi rescue $!.class))
p Row.respond_to?(:hi), Col.respond_to?(:hi)
module Mod
  extend Macros if ARGV.size < 100
end
p Mod.hi
class A1
  ARGV.size < 100 && (extend Macros)
end
p A1.hi
class A2
  (ARGV.size < 100 ? (extend Macros) : nil)
end
p A2.hi
class Sub < Row
end
p Sub.hi
p Row.is_a?(Macros), Col.is_a?(Macros)
class P
  def self.hi = 0
end
class R1 < P
  extend Macros if ARGV.size < 100
end
class R2 < P
  extend Macros if ARGV.size > 100
end
p R1.hi, R2.hi
class R3
  def self.hi = 3
  extend Macros if ARGV.size < 100
end
p R3.hi
