# A bare gets or readline reads the standard input in a program that requires stringio, whose StringIO has a
# gets of its own. Only a StringIO as self reaches that one.
require "stringio"
r, w = IO.pipe
w << (1..12).map { |n| "line #{n}\n" }.join
w.close
$stdin.reopen(r)

class Reader
  def one = gets
  def two = readline
  def self.three = gets
end

module Lines
  def four = gets
end
class Reader
  include Lines
end

def five = gets
def self.six = gets

io = StringIO.new("a\nb\n")
p gets, io.gets
p Reader.new.one, Reader.new.two, Reader.three, Reader.new.four, five, six
p [1].map { gets }
p Thread.new { gets }.value
p io.tap { p gets }.gets
p Kernel.gets
gets
io = StringIO.new
io.print
p io.string
p readline.chomp rescue p $!.class
