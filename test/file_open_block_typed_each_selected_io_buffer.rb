# As file_open_block_typed_each_mapped_io_buffer, with the Array built at
# run time by select and reject. Its class fact is a builtin's, which no IO::Buffer is:
# a native class's instances reach the facts as that class (native_new, a
# binding's self), so the inner block is spliced and the File.open block
# stays inline (infer-test checks the C has no Proc call).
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
path = File.join(Dir.tmpdir, "spinel_fob_selected_#{Process.pid}.txt")
write_values(path, [0.5, -1.0, 1.25].select { |x| x > 0 })
puts File.read(path)
write_values(path, [1.5, -2.0].reject { |x| x < 0 })
puts File.read(path)
File.delete(path)
