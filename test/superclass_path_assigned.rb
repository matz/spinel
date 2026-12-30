# `class Token < P::Base` where the module around it assigns P: the superclass is Foo::Base, not the Kit::P::Base that
# another file defines, though no load places either file (the computed require may run them first).
require_relative "superclass_path_assigned/loader"
begin
  Loader.send(ARGV.fetch(0, "file"), ARGV.fetch(1, "no/such"))
rescue LoadError
  puts "none"
end
require_relative "superclass_path_assigned/kit"
p Kit::Inner::Token.superclass.name
p Kit::Inner::Token.instance_methods(false).size
p Kit::P::Base.new(3).o
