# abort writes its message to the StringIO or the file that $stderr holds
require "stringio"
def quit(msg)
  abort msg
rescue SystemExit => e
  [e.message, e.status]
end

buf = StringIO.new
$stderr = buf
p quit("bye")
p quit("line\n")
begin
  abort "statement"
rescue SystemExit => e
  p e.message
end
v = begin; abort("value"); rescue SystemExit => e; e.message; end
$stderr = STDERR
p v, buf.string

path = "abort_replaced_stderr.tmp"
$stderr = File.open(path, "w")
p quit("to file")
$stderr.close
$stderr = STDERR
p File.read(path)
File.delete(path)

# a message with to_str writes the String
class Msg
  def to_str = "tos"
end
def quit2(m)
  abort m
rescue SystemExit => e
  e.message
end
buf = StringIO.new
$stderr = buf
p quit2(Msg.new)
$stderr = STDERR
p buf.string

# a $stderr that cannot be written raises its IOError
File.write(path, "")
[File.open(path, "w").tap(&:close), File.open(path, "r")].each do |io|
  $stderr = io
  begin
    abort "lost"
  rescue IOError => e
    $stderr = STDERR
    p e.message
  rescue SystemExit
    $stderr = STDERR
    p :exit
  end
end
File.delete(path)

# a NUL in the message and a newline at the end of it reach the File
def quit3(msg)
  abort msg
rescue SystemExit
  :exit
end
["a\0b", "a\0b\n"].each do |m|
  $stderr = File.open(path, "w")
  p quit3(m)
  $stderr.close
  $stderr = STDERR
  p File.binread(path)
  buf = StringIO.new
  $stderr = buf
  quit3(m)
  $stderr = STDERR
  p buf.string
end
File.delete(path)
