# an instance_exec block that writes an ivar of a class, beside a parameter
# that may get no argument, stays refused (CRuby stores 4)
class Post
  @count = 1
  def self.st = @count
end
Post.instance_exec { |x = 4| @count = x }
p Post.st
