# A def under a run-time condition in a reopened builtin module (Kernel,
# Comparable, Enumerable): the dispatcher the name becomes calls the arm
# that holds the def, which has to be where the dispatcher runs.

module Kernel
  if ARGV.empty?
    def hello = :hi
  end
  unless ARGV.size > 99
    def suppress(*exception_classes)
      yield
    rescue *exception_classes
    end
  end
  if ARGV.empty?
    def who(a, b = 2) = [self.class, a, b, block_given? ? yield(a) : nil]
  else
    def who(a, b = 3) = [:else, a, b]
  end
  if ARGV.size > 5
    def never = :no
  end
end

class T
  def go = hello
  def quiet = suppress(ArgumentError) { raise ArgumentError }
  def w = who(1) { |x| x * 10 }
  def nv = never
end

p T.new.go
p hello
p 1.hello
p T.new.quiet
p T.new.w
p 1.who(7)
begin
  T.new.nv
rescue NameError => e
  p e.class
  puts e.message
end

module Comparable
  if ARGV.empty?
    def cmp_hello = [:hi, self]
  end
  if ARGV.size > 5
    def cmp_never = :no
  end
  if ARGV.empty?
    def twice(n) = [self, n]
  else
    def twice(n) = [:else, n]
  end
end

p 1.cmp_hello
p "a".cmp_hello
p 1.twice(2)
p "a".twice(4)
begin
  1.cmp_never
rescue NoMethodError => e
  puts e.message
end

module Enumerable
  unless ARGV.size > 3
    def second = to_a[1]
  end
end

p [5, 6, 7].second
p({ a: 1, b: 2 }.second)

# a recursive arm that hands its block on calls the dispatcher, which
# calls the arm again
class Hash
  if ARGV.empty?
    def walk(o, &b) = o.is_a?(Hash) ? o.map { |_, v| walk(v, &b) } : yield(o)
  end
end

class Walker
  if ARGV.empty?
    def walk(o, &b) = o.is_a?(Hash) ? o.map { |_, v| walk(v, &b) } : yield(o)
  end
end

p({}.walk({ a: 1, b: { c: 2 } }) { |x| x * 3 })
p(Walker.new.walk({ a: { b: 4 } }) { |x| x + 1 })
