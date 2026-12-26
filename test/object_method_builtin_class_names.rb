# A method the program gives Object under a name some builtin class has as a
# class method (GC.count, File.size, Math.log): a program class's body and class
# methods call Object's.
class Object
  private def count = 5
  private def size = 6
  private def log(x = 1) = x
  private def open = :open
end
class B
  count
  p count, size, log(3), open
  def self.go = [count, size, self.log]
end
class C < B; end
module M
  p count, open
end
p B.go, C.go, count
def self.main_side = [count, size]
p main_side
