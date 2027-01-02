# The copy hook that stands gets clone's freeze: also where a later definition
# of it takes the original alone, and a boxed clone that sets the hook of the
# class's later definition aside keeps the object's singleton methods.
class Kept
  def initialize_clone(o, freeze: nil)
    super
    puts "first #{freeze.inspect}"
  end
end
def thawed(x) = x.clone(freeze: false)
def plain(x) = x.clone
thawed(Kept.new)
plain(Kept.new)
class Kept
  def initialize_clone(o)
    super
    puts "second"
  end
end
plain(Kept.new)
begin
  thawed(Kept.new)
rescue ArgumentError => e
  puts e.message
end

class Single
  def initialize_copy(o) = puts("one")
end
a = Single.new
all = [a, 1]
def a.hi = "hi"
puts all[0].clone.hi
a.freeze
c = all[0].clone
puts c.hi
p c.frozen?
class Single
  def initialize_copy(o) = puts("two")
end
c = all[0].clone
puts c.hi
p c.frozen?
begin
  all[0].dup.hi
rescue NoMethodError
  puts "no hi"
end
