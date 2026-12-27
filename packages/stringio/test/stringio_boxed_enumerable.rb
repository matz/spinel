# The Enumerable methods of a StringIO read out of a mixed Array walk its
# lines, as on one whose class is known: they raised NoMethodError.
require "stringio"
require "set"

def io = [StringIO.new(+"cd\nab\nab\n"), 1].first

p io.to_a
p io.entries
p io.first
p io.first(2)
p io.count
p io.include?("cd\n")
p io.sort
p io.min
p io.tally
p io.inject(:+)
p io.map(&:chomp)
p io.map { |l| l.size }
p io.select { |l| l == "ab\n" }
p io.reject { |l| l == "ab\n" }
p io.sort_by { |l| l }
p io.any?
p io.find { |l| l.start_with?("a") }
p io.group_by(&:size)
p io.partition { |l| l > "b" }
p io.each_with_index.to_a
p io.each_slice(2).to_a
p io.each_cons(2).to_a
p io.each_with_object([]) { |l, a| a << l }
p io.zip([1, 2, 3])
p io.take(1)
p io.lazy.map(&:upcase).first(1)
p io.to_set.size
p [*io]
p Array(io)

# the walk reads the stream: it stops where the method stops
x = io
x.first
p x.gets
p x.to_a
p x.to_a
x = io
x.find { |l| l == "ab\n" }
p x.pos

# a closed one raises
x = io
x.close
begin
  x.to_a
rescue IOError => e
  p e.message
end

# a class of the program beside it
class Lines
  include Enumerable

  def each
    yield "x\n"
    yield "y\n"
  end
end

[Lines.new, io].each { |e| p e.map(&:chomp), e.first }
