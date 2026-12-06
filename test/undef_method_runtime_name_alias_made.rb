# An undef_method or remove_method by a name the run gives of a name an
# alias_method by run-time names made: the name is the run's log's alone, and
# the undef or the remove takes it away there.
class A
  def self.copy(n, o) = alias_method(n, o)
  def self.drop(n) = undef_method(n)
  def self.rm(n) = remove_method(n)
  def foo = "foo"
end
n1 = "fresh_one"
n2 = "fresh_two"
A.copy(n1, :foo)
A.copy(n2, :foo)
p A.method_defined?(n1), A.method_defined?(n2)
A.drop(n1)
p A.method_defined?(n1)
A.rm(n2)
p A.method_defined?(n2)
begin
  A.rm(n2)
rescue NameError => e
  puts e.message
end
p A.new.foo
