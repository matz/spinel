# print of a splat while the program assigns $stdout, where a StringIO subclass has a print of its own and the native write
require 'stringio'
class Sio < StringIO
  def print(*a) = raise("Sio#print")
end
def pr(*a) = print(*a)
$stdout = Sio.new
pr("a", 1)
STDOUT.puts $stdout.string
