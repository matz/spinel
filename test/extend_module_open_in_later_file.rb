# `extend Kit::Utils` in `module Kit`, in a file no load places (the computed require may run it first), where a file
# taken after it opens Kit as well: Kit is the one module, and what the class body calls below the extend is known.
require_relative "extend_module_open_in_later_file/loader"
begin
  Loader.send(ARGV.fetch(0, "file"), ARGV.fetch(1, "no/such"))
rescue LoadError
  puts "none"
end
module Kit
  autoload :Base, File.expand_path("extend_module_open_in_later_file/kit/base", __dir__)
  autoload :Token, File.expand_path("extend_module_open_in_later_file/kit/token", __dir__)
  autoload :Other, File.expand_path("extend_module_open_in_later_file/kit/other", __dir__)
end
p Kit::Token.new.opts, Kit::Token.new.size, Kit::Token.esc(1)
p Kit::Other.new.opts, Kit::Other.esc(2)
