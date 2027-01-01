# A send whose first argument is a splat with more after it (`send(*list, x)`), or a splat of a call's value: the name is
# the first of all the arguments make.
class Target
  def shown(*args, &block) = [:shown, args, block&.call]
  def other(*args, k: 0) = [:other, args, k]
  def one(x) = [:one, x]
  def on_self(list) = send(*list, 9)
  def self.on_class(*args) = [:on_class, args]

  private def hidden(*args) = [:hidden, args]
end

class Forward
  def initialize(to) = @to = to
  def respond_to_missing?(*) = true

  def method_missing(*args, last)
    @to.send(*args, last)
  end
end

def say(x)
  puts "say #{x.inspect}"
  x
end

def list = say([:shown, 1])
def pass(to, *args, last) = to.send(*args, last)

t = Target.new
a = [:shown]
b = [1, 2]
none = []
p t.send(*a, 1), t.__send__(*a, *b), t.send(*a, 5, *b), a
p t.send(*none, :shown, 2), t.send(*nil, :one, 3)
p t.send(*list, 2), t.send(*list)
p t.public_send(*[:other], *b, k: 3), t.send(*a, 2) { 7 }
p pass(t, :shown, 1), pass(t, :other, 2, 3), pass(t, :one, 4)
p t.send(*say(a), say(6), *say(b))
p t.on_self([:hidden]), Target.send(*[:on_class], *b)
p 5.send(*[:+].reverse, 2), "abc".send(*%w[sub a], "z")
p Forward.new(t).shown(:x, 1)
p [2, 3].map { |x| t.send(*a, x) }
p t.send(*a, t.send(*a, 1))

begin
  t.public_send(*[:hidden].reverse, 1)
rescue NoMethodError => e
  puts e.message
end
