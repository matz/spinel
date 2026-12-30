# A computed require that may run first keeps the files loaded after it out of the load order. A class statement still
# runs after the file that defines its superclass, whichever require or autoload brings the two in, so its body's calls
# of the superclass's macros are the calls they read as. (Digest has a class named Base too.)
require_relative "superclass_file_unplaced/loader"
begin
  Loader.send(ARGV.fetch(0, "file"), ARGV.fetch(1, "no/such/file"))
rescue LoadError
  puts "no such file"
end
require_relative "superclass_file_unplaced/kit"

t = Kit::Token.new({ a: 2 })
t.size = 3
p t.size, t.color, t.options, Kit::Token::DEFAULTS["b"]
c = Kit::Cookie.new
c.path = "/"
p c.path, c.color, c.sum("abc")
