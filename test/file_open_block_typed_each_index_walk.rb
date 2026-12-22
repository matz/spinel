# As file_open_block_typed_each_filled_io_buffer, with the Array's length read
# from a reader named like Thread#value and an each_with_index elsewhere in the
# program. Its blockless arm asks `e.receiver.equal?(recv)`, whose receiver may
# be any class: an identity query calls no method of its operands', so it hands
# no such value to IO::Buffer's own methods, and the File.open block stays
# inline (infer-test checks the C has no Proc call). It writes to File::NULL,
# as Process.pid in a path widens the same facts by itself.
def write_values(path, values)
  File.open(path, "w") do |f|
    values.each { |v| f.puts v.to_s }
  end
  values.sum
end

class Node
  attr_reader :value

  def initialize(value) = @value = value
end

buf = IO::Buffer.new(4)
p buf.size
["a", "b"].each_with_index { |s, i| p [s, i] }
nodes = [Node.new([1.5, 2.5])]
p write_values(File::NULL, Array.new(nodes[0].value.length, 0.5))
