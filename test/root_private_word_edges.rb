# A `private :name` word on Object: the failed call's arguments, a String name, a class under a builtin one,
# a builtin class that opens the name again, and a block operand that is no proc
class Object
  private :methods, :to_s
  private "frozen?"
end
class Integer
  public :methods
end
class Oops < StandardError; end
class Plain; end

p 1.methods.class
begin
  "s".methods(false, 2)
rescue NoMethodError => e
  p e.args, e.name, e.receiver
end
begin
  "s".methods
rescue NoMethodError => e
  p e.args
end
p Oops.new.to_s, Oops.new("m").to_s, 1.to_s
begin
  Plain.new.to_s
rescue NoMethodError => e
  puts e.message
end
begin
  2.5.frozen?
rescue NoMethodError => e
  puts e.message
end
begin
  "s".methods(&7)
rescue TypeError, NoMethodError => e
  puts e.class
end
begin
  "s".methods(&nil)
rescue TypeError, NoMethodError => e
  puts e.class
end
