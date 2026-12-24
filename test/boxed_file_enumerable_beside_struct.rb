# Enumerable's walks with a block on a boxed File read its lines, also in a
# program with a Struct, or a class that answers each or the name itself: the
# dispatch had no arm for an IO there, and raised NoMethodError.
require "tmpdir"

Pair = Struct.new(:a, :b)

class Own
  include Enumerable
  def each
    yield 1
    yield 2
  end
  def map = "own map"
end

Path = File.join(Dir.tmpdir, "boxed_file_enum_#{$$}.txt")
File.write(Path, "a\nb\nc\n")

def file = [File.open(Path), 1].first

p file.find_index { |l| l == "b\n" }
p file.find { |l| l > "a\n" }
p file.map { |l| l.chomp }
p file.partition { |l| l == "b\n" }
p file.min_by { |l| -l.ord }
p file.group_by { |l| l == "a\n" }
p file.flat_map { |l| [l, 1] }
p file.count { |l| l != "a\n" }
p file.any? { |l| l == "c\n" }, file.all? { |l| l == "c\n" }, file.none? { |l| l == "x" }
p file.inject { |a, l| a + l }
p file.each_with_index { |l, i| p [l, i] }.class
p file.each_entry { |l| p l }.class
p file.each { |l| p l }.class
p file.each_with_object([]) { |l, a| a << l }
p file.take_while { |l| l != "c\n" }, file.drop_while { |l| l != "c\n" }

[file, [1, 2], Own.new, Pair.new(5, 6)].each { |v| p v.map { |x| x } }

begin
  file.index { |l| l }
rescue NoMethodError => e
  puts e.message.sub(/#<File.*/, "File")
end
begin
  file.each_pair { |l| l }
rescue NoMethodError => e
  puts e.message.sub(/#<File.*/, "File")
end
File.delete(Path)
