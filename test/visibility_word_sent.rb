# A visibility word with a name the run gives, sent to the class it stands in or written in the block of a walk.
def pick(x) = (puts "pick #{x.inspect}"; x)

def show(k)
  p [k, k.private_instance_methods(false).sort, k.protected_instance_methods(false).sort]
  p((k.new.x rescue $!.message))
end

class Sent
  def x = 1
  def y = 2
  def z = 3
  send(:private, pick(:x))
  self.send(:protected, *pick([:y]))
  __send__("private", pick("z"), pick(:x))
  self.public(pick(:z))
end
show Sent

class SentOnClass
  def self.a = 1
  def self.b = 2
  def x = 3
  send(:private_class_method, pick(:a))
  self.private_class_method(pick(:b))
end
show SentOnClass
p((SentOnClass.a rescue $!.message), (SentOnClass.b rescue $!.message))

class Walked
  def x = 1
  def y = 2
  def z = 3
  pick([:x, :y, :z]).each { |n| private n }
  pick([:x]).each { |n| public n unless n == :y }
  r = pick([:z]).each { |n| protected(n) }
  p r
  pick([]).each { |n| public n }
end
show Walked

class Fails
  def x = 1
  def y = 2
  begin
    pick([:x, nil]).each { |n| private n }
  rescue TypeError => e
    puts e.message
  end
  begin
    send(:private, pick(nil))
  rescue TypeError => e
    puts e.message
  end
end
show Fails

# (an instance's own send is no class's)
class Mailer
  def send(to) = [:mail, to]
end
p Mailer.new.send("a")
