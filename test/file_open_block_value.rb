# File.open with a block answers the block's value: typed as the block's
# last statement, not boxed, so a writer that ends in one compiles void
# where nothing reads it, even under a caller named like a core method.

require "tmpdir"

PATH_A = File.join(Dir.tmpdir, "spinel_file_open_block_value_#{Process.pid}.txt")
File.write(PATH_A, "hello\nworld\n")

module PredWriter
  def self.write_scalar(path, preds)
    File.open(path, "w") do |f|
      i = 0
      while i < preds.length
        f.puts preds[i].to_s
        i += 1
      end
    end
  end
end

module Runner
  def self.run(out)
    PredWriter.write_scalar(out, [1.5, 2.5])
  end
end

def read_all(path) = File.open(path) { |f| f.read }
def line_count(path) = File.open(path) { |f| f.readlines.size }
def first_index(path, s) = File.open(path) { |f| f.read.index(s) }
def maybe(path, c) = File.open(path) { |f| c ? nil : 3 }
def ratio(path) = File.open(path) { |f| f.read.size / 4.0 }
def with_next(path, c) = File.open(path) { |f| next "early" if c; 3 }
def with_break(path, c) = File.open(path) { |f| break :out if c; 3 }
def passed(path, x) = File.open(path) { |f| yield x }
def str_or_nil(path, c) = File.open(path) { |f| c ? nil : "ok" }

class Greeter
  def hi = "hi"
end
def obj_or_nil(path, c) = File.open(path) { |f| c ? nil : Greeter.new }

Runner.run(PATH_A)
p File.read(PATH_A)
File.write(PATH_A, "hello\nworld\n")
p read_all(PATH_A)
p line_count(PATH_A) + 1
p first_index(PATH_A, "w"), first_index(PATH_A, "z")
p maybe(PATH_A, true), maybe(PATH_A, false)
p [maybe(PATH_A, true), maybe(PATH_A, false)]
p ratio(PATH_A)
p with_next(PATH_A, true), with_next(PATH_A, false)
p with_break(PATH_A, true), with_break(PATH_A, false)
p passed(PATH_A, 1) { |u| u + 1 }
p passed(PATH_A, "a") { |u| u + "b" }
# a nil answer is the call's own, not a diverging one, under a rescue modifier
r = File.open(PATH_A) { nil } rescue (1..3)
p r
# and a String or object answer that may be nil keeps its nil
p str_or_nil(PATH_A, false).upcase
begin
  str_or_nil(PATH_A, true).size
rescue NoMethodError => e
  p e.message
end
begin
  obj_or_nil(PATH_A, true).hi
rescue NoMethodError => e
  p e.message
end
p obj_or_nil(PATH_A, false).hi
# a nil answer inside a begin with an ensure, under a rescue modifier
e = (begin
  File.open(PATH_A) { nil }
ensure
  puts "closed"
end) rescue (1..3)
p e
fs = (begin; File.open(PATH_A) { nil }; ensure; 0; end) rescue "s"
p fs
fo = (begin; File.open(PATH_A) { nil }; rescue IOError; nil; end) rescue Greeter.new
p fo.nil?
# an Array answer keeps its elements' nil
rows = File.open(PATH_A) { |f| [str_or_nil(PATH_A, true), str_or_nil(PATH_A, false)] }
rows.each do |v|
  begin
    p v.size
  rescue NoMethodError => e
    p e.message
  end
end
File.delete(PATH_A)
