# a bare system with a value or a splat where the class has a define_method of a name the run gives, in the class or one above it
class H
  %i[system other].each { |n| define_method(n) { |*a| [n, a] } }
  def run(v) = system("echo", v)
end
class I < H
  def all(*a) = system(*a)
end
class J
  %i[one two].each { |n| define_method(n) { n } }
end
def splat(*a) = system(*a)
p H.new.run("x"), I.new.all("a", "b"), J.new.two
p splat("test", "-d", ".", { chdir: "/" })
