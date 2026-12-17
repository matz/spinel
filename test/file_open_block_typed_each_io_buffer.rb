# A typed Array's `each` inside File.open's block, in a program that uses
# IO::Buffer, whose `each` yields. The receiver can hold no IO::Buffer (its
# class facts hold only a builtin Array), so the inner block is spliced and
# the File.open block stays inline (infer-test checks the C has no Proc call).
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
path = File.join(Dir.tmpdir, "spinel_fobtb_#{Process.pid}.txt")
write_values(path, [0.5, 1.25])
puts File.read(path)
File.delete(path)
