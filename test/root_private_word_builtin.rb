# A `private :name` word on Object or Kernel closes a builtin method of that name to a call with a receiver
class Object
  private :methods, :frozen?
end
module Kernel
  private :itself
end

def attempt
  yield
rescue NoMethodError => e
  e.message
end

class Plain
  def inside = [self.methods.class, frozen?, itself.class]
end

values = [1, 2.5, "s", :sym, nil, true, [1], { a: 1 }, 1..2, Plain.new, Plain, Kernel]
values.each do |v|
  puts attempt { v.methods }
  puts attempt { v.frozen? }
end

[1, "a", nil].each do |x|
  puts attempt { x.methods }
  puts attempt { x.frozen? }
end
puts attempt { 3.itself }
puts attempt { "s".itself }
puts attempt { nil.itself }
puts attempt { [3].methods(false) }
puts attempt { [3].map { |e| e }.itself }
puts attempt { 1.public_send(:methods) }
puts attempt { nil.public_send(:frozen?) }

p 1.send(:methods).class
p "s".__send__(:methods).class
p nil.send(:frozen?)
p [1].send(:itself)
p Plain.new.inside

calls = 0
begin
  1.methods(calls += 1)
rescue NoMethodError
  p calls
end
