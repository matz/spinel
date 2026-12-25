class A
  def foo = 1
end
n = ARGV.empty? ? :bar : :foo
p A.method_defined?(n)
class A
  def bar = 2
end
p A.method_defined?(n)
