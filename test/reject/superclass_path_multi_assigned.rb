# As test/superclass_path_assigned.rb, where a multiple assignment writes the path's first name, or
# `Path::Name ||= value`: the superclass is the class assigned, not the one of the same path that another file defines.
require_relative "superclass_path_multi_assigned/loader"
begin
  Loader.send(ARGV.fetch(0, "file"), ARGV.fetch(1, "no/such"))
rescue LoadError
  puts "none"
end
require_relative "superclass_path_multi_assigned/kit"
p Kit::Inner::Multi.superclass.name, Kit::Inner::Multi.instance_methods(false).size
p Kit::Inner::Or.superclass.name, Kit::Inner::Or.instance_methods(false).size
p Kit::P::Base.new(3).o, Kit::Q::Base.new(4).o
