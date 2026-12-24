require "stringio"
require "set"
# A String argument read out of a container, beside a receiver that may be
# a native object or a builtin, runs once and reaches the builtin's arm:
# a File or $stdout given write(a, b) of such arguments raised NoMethodError
words = ("a".."z").to_a * 3
def pick(a, n) = a[n]
3.times do |i|
  x = pick([StringIO.new(+""), $stdout, File.open(File::NULL, "w")], i)
  x.write(words.shift(1).first, words.shift(1).first)
  x.print(words.shift(1).first, words.shift(1).first)
  x.puts(words.shift(1).first, words.shift(1).first)
  p(x.is_a?(StringIO) ? x.string : words.size)
end
2.times do |i|
  x = pick([StringIO.new(+""), $stdout], i)
  x.write(words.shift(1).map { |v| v }.first, "-")
  x << words.shift(1).first
  puts
end
3.times do |i|
  x = pick([Set["a", "x"], ["a", "x"], +"xa"], i)
  p x.include?(%w[x a][i % 2]), words.size
end
p words.size
