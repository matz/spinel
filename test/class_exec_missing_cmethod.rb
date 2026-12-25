# a class method no class has stays a NoMethodError beside an exec call
# whose block is given arguments

class Post
  def self.l = 1
  def self.run = class_exec(2) { |a, b = 9| [a, b] }
end
module M
  def self.l = 1
end
p Post.class_exec(1) { |a, b = 9| a }
p Post.instance_exec(1) { |a, *r| a }
p Post.class_exec(1) { |a, k: 2| [a, k] }
p Post.instance_exec(1) { 1 }
p Post.run
p M.module_exec(3) { |a, b = 4| a + b }
p((Post.zi rescue $!.class))
p((M.zi rescue $!.class))
begin
  Post.zi
rescue NoMethodError => e
  p e.name
end

# a writer of the class's own takes a nil from the block
class Kept
  def self.v=(x)
    @v = x
  end

  def self.v = @v
end
Kept.class_exec(nil) { |x| self.v = x }
p Kept.v
Kept.class_exec(3) { |x, y = nil| self.v = y }
p Kept.v
Kept.v = 1
p Kept.v
