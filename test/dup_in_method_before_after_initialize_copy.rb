# A dup or clone inside a method that runs both before and after a reopening
# defines initialize_copy runs the hook only once the def has run.
def id(v) = v

class Pair
  attr_accessor :t
end

def dup_of(x) = x.dup
def clone_of(x) = x.clone

typed = Pair.new
boxed = id(Pair).new
p dup_of(typed).t
p clone_of(typed).t
p dup_of(boxed).t

class Pair
  def initialize_copy(o) = @t = [o.t, :hooked]
end

p dup_of(typed).t
p clone_of(typed).t
p dup_of(boxed).t
p dup_of(Pair.new).t
