# A `send` of the program's own takes the declaration's name as its argument.
class Post
  def send(what, to) = "#{what} to #{to}"
  def run = send(:attr_accessor, :home)
end
p Post.new.run
