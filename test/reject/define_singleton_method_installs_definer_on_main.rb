# A top-level define_singleton_method that installs main's own
# define_singleton_method: the later top-level call runs that block, which
# prints the name and defines nothing, so it is no definition of main's
# method to register. The first call is refused, as any top-level
# define_singleton_method is where the program has a definer of its own.
define_singleton_method(:define_singleton_method) { |n| p n }
define_singleton_method(:m) { |k: 1| k }
p respond_to?(:m, true)
