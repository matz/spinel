# A splat to a native method whose bindings take fixed counts of arguments, on
# a receiver that may be of more than one class: the count is known at run time.
require 'stringio'
class Src
  def gets(*a) = "src#{a.size}"
  def read(*a) = "read#{a.size}"
  def seek(*a) = a.sum
  def getc(*a) = a.size
end
class Sub < StringIO
  def twice(a) = [gets(*a), gets(*a)]
end
def line(io, *a) = io.gets(*a)
def part(io, a) = io.read(*a)
def lead(io, a) = io.gets(",", *a)
def go(io, a) = io.seek(*a)
def one(io, a) = io.getc(*a)

s = StringIO.new("a\nb,c\nd,e\nrest of it")
[s, Src.new].each do |io|
  p line(io)
  p line(io, ",")
  p line(io, ",", 1)
  p lead(io, [])
  p lead(io, [2])
  p go(io, [2])
  p go(io, [1, 0])
  p part(io, [])
  p part(io, [3])
end
begin
  line(s, 1, 2, 3)
rescue ArgumentError => e
  puts e.message
end
begin
  line(s, :x)
rescue TypeError => e
  puts e.message
end
[StringIO.new("x\ny\n"), Src.new].each { |io| p io.public_send(:gets, *[]) }
# an Integer from one class, a String or nil from the other
[StringIO.new("xy"), StringIO.new(""), Sub.new("z"), Src.new].each { |io| p one(io, []) }
p Sub.new("m\nn\n").twice([])
