# An assigned $stdin is what $stdin reads and what the bare gets, readline
# and readlines read: both kept reading the process's own standard input.
require "stringio"
require "tmpdir"

$stdin = StringIO.new("a\nb\nc\nd e\nf\ng\n")
p $stdin.gets
p gets
p readline
p gets(" ")
p Kernel.gets
p readlines
p gets
begin
  readline
rescue EOFError => e
  p e.message
end

def input(text)
  $stdin = StringIO.new(text)
  yield
ensure
  $stdin = STDIN
end

r = input("1\n2\n3\n") do
  sum = 0
  while (line = gets)
    sum += line.to_i
  end
  sum
end
p r
p $stdin.equal?(STDIN), $stdin.fileno

p input("x y\nz\n") { gets&.split }
p input("k\n") { $stdin.each_line.map(&:chomp) }

class Reader
  def gets = "own"
  def read = gets
  def line = Kernel.gets
end
input("kernel\n") do
  p Reader.new.read, Reader.new.line
end

path = File.join(Dir.tmpdir, "as_stdin_#{$$}.txt")
File.write(path, "f1\nf2\nf3\n")
$stdin = File.open(path)
p gets, $stdin.gets, $stdin.lineno, readlines
$stdin.close
$stdin = STDIN
File.delete(path)
p gets
