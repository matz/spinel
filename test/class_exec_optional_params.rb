# the optional, rest and keyword parameters of a block that class_exec,
# module_exec or instance_exec runs on a class take their defaults when no
# argument is given
class Post
  @count = 7
  def self.run = Post.class_exec { |x = 4| [x, @count] }
  def self.label = "post"
end
module Mix; end

p Post.instance_exec { |x = 4| x }
p Post.class_exec { |x = 4| x }
p Post.class_exec(1) { |x = 4| x }
p Post.class_exec { |*r| r }
p Post.class_exec(1, 2) { |a, *r| [a, r] }
p Post.class_exec { |k: 2| k }
p Post.class_exec(k: 3) { |k: 2| k }
p Post.class_exec(1) { |a, b = (a + 1)| [a, b] }
p Post.class_exec { |x = label, y = self| [x, y] }
p Post.run
p Mix.module_exec { |x = 6, *r, k: 1| [x, r, k] }
p Mix.module_exec(2, 3, k: 4) { |x = 6, *r, k: 1| [x, r, k] }

held = proc { |x = 9, *r| [x, r] }
p Post.instance_exec(&held)
p Post.class_exec(&held)
p Post.class_exec(1, 2, &held)
def go(&b) = Post.class_exec(&b)
p go { |x = 10| x }

class Post
  define_method(:dm) { |x = 11, *r, k: 12| [x, r, k] }
end
p Post.new.dm
p Post.new.dm(1, 2, k: 3)
