# system's options in an object of a subclass whose own methods answer something else
def run(*a) = system(*a)
class Odd < Hash
  def dup = {}
  def delete(k) = nil
  def each = nil
end
odd = Odd.new
odd[:chdir] = "/"
odd[:exception] = true
p run("pwd", odd)
begin
  run("no_such_command_here", odd)
rescue SystemCallError => e
  p e.class
end
p odd.size
