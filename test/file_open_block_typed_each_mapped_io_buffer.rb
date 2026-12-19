# As file_open_block_typed_each_io_buffer, with the Array built at run time
# by map (a block, and &:sym). What map answers with a block is a new Array
# (or a Hash for to_h), never an IO::Buffer, and an Enumerator only when the
# receiver is lazy: the class facts keep it so, the inner block is spliced
# and the File.open block stays inline (infer-test checks the C has no Proc call).
require "tmpdir"

def write_values(path, values)
  File.open(path, "w") do |f|
    values.each { |v| f.puts v.to_s }
  end
  0
end

buf = IO::Buffer.new(4)
buf.set_value(:U8, 1, 7)
buf.each(:U8, 0, 2) { |off, v| p [off, v] }
path = File.join(Dir.tmpdir, "spinel_fobtm_#{Process.pid}.txt")
write_values(path, ["0.5", "1.25"].map(&:to_f))
puts File.read(path)
write_values(path, [1, 2].map { |i| i * 0.5 })
puts File.read(path)
File.delete(path)
