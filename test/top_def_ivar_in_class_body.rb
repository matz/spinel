# A top-level def called in a class body runs on the class.
def get_foo = @foo
class A
  @foo = 1
  p get_foo
end
