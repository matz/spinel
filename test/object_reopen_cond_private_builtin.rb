# A private word of an Object reopening on a builtin method closes the method
# where it runs: under a condition, and in a begin with an ensure.
class Object
  private :methods if ARGV.empty?
  private :frozen? if ARGV.size > 99
  begin
    private :instance_variables
  ensure
    nil
  end
end
begin
  "s".methods
  puts "no raise"
rescue NoMethodError => e
  p e.name
end
begin
  "s".methods(false, 2)
rescue NoMethodError => e
  p e.name
end
begin
  p [1].methods.size > 0
rescue NoMethodError => e
  p e.message
end
p "s".frozen?
p 1.frozen?
begin
  o = Object.new
  o.instance_variables
  puts "no raise"
rescue NoMethodError => e
  p e.name
end
begin
  "s".instance_variables
  puts "no raise"
rescue NoMethodError => e
  p e.name
end
begin
  "s".instance_variables(false, 2)
rescue NoMethodError => e
  p e.name
end
