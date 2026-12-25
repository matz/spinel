# A send or public_send by a run-time name on an IO reaches its own public writers
# (puts, print, write), which Kernel's private puts and print do not stand for.
io = $stdout
io.send([:puts, :itself][ARGV.size], "a")
io.public_send([:print, :itself][ARGV.size], "b\n")
io.public_send([:puts, :itself][ARGV.size], "c")
io.public_send([:write, :itself][ARGV.size], "d
")
class Writer
  def attach = (@io = $stdout)
  def put_line = @io.public_send([:puts, :itself][ARGV.size], "line")
end
w = Writer.new
w.attach
w.put_line
