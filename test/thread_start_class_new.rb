# Neither thread constructor sends new to Class.
class Class
  def new(*args, &block) = :custom
end

p Thread.start { 1 }.value
p Thread.fork { 2 }.value
