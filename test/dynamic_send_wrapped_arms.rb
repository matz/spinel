# A send by a run-time name whose arm a rewrite puts something around ($_'s write, the check for an assigned $stdin, a
# query ENV answers nil, a split by the receiver's class): the arm is still the name's.
require "stringio"
class Reader
  def read(op) = self.send(op)
  def lines(op) = self.send(op)
end
def read_line(io, op)
  p io.send(op), $_
end
def has(op, key) = ENV.send(op, key)

io = StringIO.new("one\ntwo\n")
read_line(io, ARGV.empty? ? :gets : :readline)
read_line(io, ARGV.empty? ? :readline : :gets)
$stdin = StringIO.new("abc\ndef\nghi\n")
p Reader.new.read(ARGV.empty? ? :gets : :readline)
p Reader.new.read(ARGV.empty? ? :readline : :gets)
p Reader.new.lines(ARGV.empty? ? :readlines : :gets)
p ENV.send(ARGV.empty? ? :value? : :has_value?, :needle)
p has(ARGV.empty? ? :has_value? : :value?, :needle)

# a class of the program's with a gets of its own, whose call leaves $_ alone
class Mine
  def gets = "mine"
  def readline = "mine line"
end
read_line(StringIO.new("four\n"), ARGV.empty? ? :gets : :readline)
read_line(StringIO.new("five\n"), ARGV.empty? ? :readline : :gets)
read_line(Mine.new, ARGV.empty? ? :gets : :readline)
read_line(Mine.new, ARGV.empty? ? :readline : :gets)
