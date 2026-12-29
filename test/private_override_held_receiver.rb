# A method a subclass makes private, called on a held self whose own class has it
# public: push on a copy, and a send the program defines.
class Pushes
  def push(_) = :a
  def go = self.dup.push(7)
end
class NoPush < Pushes
  def push(_) = :b
  private :push
end
p Pushes.new.go
begin
  p NoPush.new.go
rescue NoMethodError
  p :private
end

class Sends
  def send(_) = :a
  def go(name)
    x = self
    x.send(name)
  end
end
class NoSend < Sends
  def send(_) = :b
  private :send
end
p Sends.new.go(:anything)
begin
  p NoSend.new.go(:anything)
rescue NoMethodError
  p :private
end
