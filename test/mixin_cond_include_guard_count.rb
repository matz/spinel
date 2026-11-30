# A call through a guarded copy's entry at a count the versions do not take
# raises the ArgumentError of the method it reaches: the copy's where the
# include ran, the method behind it where it did not.

def try
  yield
rescue ArgumentError => e
  [ArgumentError, e.message]
end

class B
  def foo(n) = [:b, n]
end
module M
  def foo(n) = [:m, n]
end
class Ran < B; include M if ARGV.size < 3; end
class Skipped < B; include M if ARGV.size > 3; end

ran = Ran.new
p(try { ran.foo(1, 2) })
p(try { ran.foo })
p(ran.foo(3))
skipped = Skipped.new
p(try { skipped.foo(1, 2) })
p(try { skipped.foo })
p(skipped.foo(3))
[Ran.new, Skipped.new].each do |o|
  p(try { o.foo(1, 2) })
  p(try { o.foo })
end

module R
  def respond_to?(n) = :r
end
class RRan; def x = 1; include R if ARGV.size < 3; end
class RSkipped; def x = 1; include R if ARGV.size > 3; end

[RRan.new, RSkipped.new].each do |o|
  p(try { o.respond_to?(:x, true) })
  p(try { o.respond_to?(:x) })
  p(try { o.respond_to?(:y, true) })
end
