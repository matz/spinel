# A name the program makes private on Object is hidden from respond_to? of
# a builtin value asked by a name the run gives, unless the builtin class
# answers one of its own.
class Object; private :methods; end
name = :methods
name = nil if ARGV.size > 99
p "s".respond_to?(name)
class Object; private :frozen?; private :to_s; end
[:methods, :frozen?, :to_s].each do |m|
  p [m, "s".respond_to?(m), 1.respond_to?(m), [1].respond_to?(m), 1.respond_to?(m, true)]
end
