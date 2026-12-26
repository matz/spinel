# A top-level def called from a class's method reads and writes that object's
# instance variables.
def get_foo
  @foo
end
class A
  def initialize = @foo = 5
  def go = get_foo
end
p A.new.go
