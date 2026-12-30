# rubygems/core_ext/kernel_warn.rb: the program takes a function out of
# Kernel, defines its own, and calls the one it replaced.
module Kernel
  original = instance_method(:format)
  remove_method :format
  define_method(:format) { |*args| "<" + original.bind_call(self, *args) + ">" }
  private :format
end
puts format("%03d", 7)
puts format("%s-%s", "a", "b")

begin
  module Kernel; remove_method :no_such_function; end
rescue NameError => e
  puts e.class
end
begin
  Class.new { remove_method :format }
rescue NameError => e
  puts e.class
end

# with no new definition the function is gone, and a Method of it stays
kept = method(:sprintf)
module Kernel; remove_method :sprintf; end
begin
  sprintf("%d", 1)
rescue NoMethodError => e
  puts "#{e.class} #{e.name}"
end
begin
  module Kernel; remove_method :sprintf; end
rescue NameError => e
  puts e.class
end
puts kept.call("%d", 2)
module Kernel
  def sprintf(*) = "again"
end
puts sprintf("%d", 3)
p Kernel.format("%d", 4), Kernel.sprintf("%d", 5)
module Kernel
  remove_method :format
  p private_method_defined?(:format)
end
begin
  format("%d", 6)
rescue NoMethodError => e
  p e.name
end
