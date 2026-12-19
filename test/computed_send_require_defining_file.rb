# spinel: not-cruby -- CRuby loads defs.rb at the first send; Spinel compiled its methods at its literal require and raises NotImplementedError instead
# A require by a computed-name send is no load the compiler places. It
# runs a file of plain statements where it stands, as CRuby does, and
# answers false after (a file the program requires by no literal path is
# none it may name: LoadError). A file that defines methods or classes has them
# compiled at its literal require, so such a send cannot run it ahead of
# that: it raises NotImplementedError, and answers false once the literal
# require has run it.
class Todo
  def self.declare(name) = (@names ||= []) << name.to_s
  def self.names = @names
end
n = ARGV.size > 9 ? :hash : :require
dir = File.join(__dir__, "computed_send_require_defining_file")
p $plain
p send(n, File.join(dir, "plain"))
p $plain
p send(n, File.join(dir, "plain"))
begin
  p send(n, File.join(dir, "defs"))
rescue NotImplementedError => e
  puts e.message
end
Todo.declare(:a)
p Todo.names
require_relative "computed_send_require_defining_file/defs"
Todo.declare(:b)
p Todo.names
p Kernel.send(n, File.join(dir, "defs"))
require_relative "computed_send_require_defining_file/plain"
# a literal require that raised has begun the file's load: the send runs it again, as CRuby retries it
begin
  require_relative "computed_send_require_defining_file/fails"
rescue => e
  puts e.message
end
p send(n, File.join(dir, "fails"))
p Todo.retried
