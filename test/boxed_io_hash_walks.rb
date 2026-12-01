# each_pair, each_key and each_value are Hash methods: on an IO read out of
# an Array they raise NoMethodError, as CRuby does, and read no line
require "tmpdir"
path = File.join(Dir.tmpdir, "boxed_io_hash_walks_#{$$}.txt")
File.write(path, "x\nyy\n")
def io_of(path) = [[1, 22], File.open(path)][ARGV.size + 1]
def show(tag)
  p [tag, yield]
rescue NoMethodError => e
  p [tag, e.message.sub(/#<File:.*?>/, "#<File>")]
end
show(:each_pair) { io_of(path).each_pair { |l| p l } }
show(:each_key) { io_of(path).each_key { |l| p l } }
show(:each_value) { io_of(path).each_value { |l| p l } }
pr = proc { |l| p l }
show(:each_pair_proc) { io_of(path).each_pair(&pr) }
show(:each_key_proc) { io_of(path).each_key(&pr) }
show(:each_value_proc) { io_of(path).each_value(&pr) }
r, w = IO.pipe
w.puts "open"
w.close
show(:pipe) { [[1], r][ARGV.size + 1].each_pair { |l| p l } }
p r.gets
File.delete(path)
