# A method_missing that is only `super`, called for a private method whose
# name a top-level def under a run-time condition also has: the hook takes the
# call and its error tells whether the private def ran. Another class's def of
# the name under a condition, which nothing calls, is not refused for it.
class A
  def method_missing(n, *a) = super
end
class A
  private def foo = 4
end
class C
  if ARGV.empty?
    def foo = 1
  end
end
C.new
puts((A.new.foo rescue $!.message))
if ARGV.empty?
  private def foo = 7
end
puts((A.new.foo rescue $!.message))

if ARGV.size > 3
  private def bar = 7
end
puts((A.new.bar rescue $!.message))
puts((A.new.bar(1) { 2 } rescue $!.message))
puts(([A.new, 3][ARGV.size].bar rescue $!.message))
