# A call with a splat on a value that may be IO or an object of the
# program's own class, whose method takes any number of arguments: IO's arm
# spreads the list by its length, a list too long for it included.
require 'tmpdir'

class Box
  def readlines(*a) = a
  def read(*a) = [:read, *a]
end

def call(name, recv, *args)
  recv.public_send(name, *args)
end

def error
  yield
rescue ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

path = "#{Dir.tmpdir}/class_value_arm_long_splat.#{Process.pid}"
File.write(path, "a\nb\n")
begin
  p call(:readlines, IO, path)
  p call(:readlines, IO, path, 'b')
  p call(:readlines, IO, path, "\n", 1)
  p call(:read, IO, path)
  p call(:read, IO, path, 2)
  p call(:read, IO, path, 2, 1)
  p call(:readlines, Box.new)
  p call(:readlines, Box.new, 1, 2, 3, 4, 5, 6)
  p call(:read, Box.new, 1, 2, 3, 4, 5, 6)
  error { call(:readlines, IO) }
  error { call(:readlines, IO, 1, 2, 3, 4) }
  error { call(:readlines, IO, 1, 2, 3, 4, 5, 6) }
  error { call(:read, IO, 1, 2, 3, 4, 5, 6) }
  lines = :readlines.to_proc
  p lines.call(IO, path)
  p lines.call(Box.new, 1, 2, 3, 4, 5)
ensure
  File.unlink(path)
end
