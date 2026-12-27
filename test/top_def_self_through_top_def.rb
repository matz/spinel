# A top-level def called through another one runs on the same self.
def count = (@c = (@c || 0) + 1)
def who = [self.class, count]
class Foo
  def go = who
end
p who
p Foo.new.go
