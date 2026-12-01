# index with a block on a boxed value is checked as index: an IO raises
# NoMethodError (IO has find_index, and no index), an Integer's message
# names index, and a String raises String#index's ArgumentError
require "tmpdir"
path = File.join(Dir.tmpdir, "boxed_block_index_name_#{$$}.txt")
File.write(path, "a\nb\n")
def io_of(path) = [[1, 22], File.open(path)][ARGV.size + 1]
def show(tag)
  p [tag, yield]
rescue NoMethodError, ArgumentError => e
  p [tag, e.class, e.message.sub(/#<File:.*?>/, "#<File>")]
end
show(:io_index) { io_of(path).index { |l| l == "b\n" } }
pr = proc { |l| l == "b\n" }
show(:io_index_proc) { io_of(path).index(&pr) }
show(:io_find_index) { io_of(path).find_index { |l| l == "b\n" } }
show(:array_index) { [[1, 22], 5][ARGV.size].index { |x| x == 22 } }
show(:integer_index) { [[1, 22], 5][ARGV.size + 1].index { |x| x == 22 } }
show(:string_index) { [[1, 22], "ab"][ARGV.size + 1].index { |x| x == "b" } }
File.delete(path)
