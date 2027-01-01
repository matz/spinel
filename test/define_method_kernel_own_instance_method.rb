# An `instance_method` the program makes by define_method is the one a later class body's lookup runs, so no method is
# made of Kernel's there.
class Module
  define_method(:instance_method, Kernel.instance_method(:itself))
end
begin
  class Late
    define_method(:bar, Kernel.instance_method(:itself))
  end
rescue ArgumentError
end
p Late.instance_methods(false)
begin
  Late.new.bar
rescue NoMethodError => e
  puts e.message
end
