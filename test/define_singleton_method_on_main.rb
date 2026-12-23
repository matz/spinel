# A define_singleton_method at the top level, bare or on `self`, defines a
# singleton method of main, as a top-level `def self.m` does: a bare call
# and `respond_to?` at the top level see it once it has run, another object
# does not, and a top-level def of the name stays the other objects' own.
class Other   # (a definer of its own that main never reaches)
  def self.define_singleton_method(n, &b) = "other #{n}"
end
class Opts
  def define_singleton_method(n) = n
end
class Named   # (one an alias makes, in a class main is no instance of)
  def impl(n) = n
  alias define_singleton_method impl
end

p respond_to?(:hi)
define_singleton_method(:hi) { "hi" }
p hi, self.hi, respond_to?(:hi)
p Object.new.respond_to?(:hi)

self.define_singleton_method(:add) { |a, b = 10| a + b }
p add(1), add(1, 2)

define_singleton_method(:kw) { |k: 1| k }
self.define_singleton_method(:pos_kw) { |a, k:| [a, k] }
p kw(k: 2), kw, pos_kw(0, k: 3)

define_singleton_method(:layout) { |a = 1, b| [a, b] }
define_singleton_method(:rest) { |a, *more| [a, more] }
define_singleton_method(:with_block) { |&b| b.call(2) }
p layout(2), layout(3, 4), rest(1, 2, 3), with_block { |x| x * 5 }
if respond_to?(:layout)
  define_singleton_method(:nested) { |a = 1, b| [a, b] }
end
p nested(2)

n = 5
define_singleton_method(:twice) { n * 2 }
p twice
n = 7
p twice

def who = "object"
define_singleton_method(:who) { "main" }
p who
p Object.new.send(:who)

class Caller
  def call_hi = hi
end
begin
  Caller.new.call_hi
rescue NameError => e
  p e.class
end
