# dup and clone of a boxed IO::Buffer or exception, which copied the native struct or gave the original back
buffer = IO::Buffer.new(16)
buffer.set_string("one")
values = [buffer, RuntimeError.new("text").freeze, 1]
d, c = values[0].dup, values[0].clone
buffer.set_string("two")
p d.get_string(0, 3), c.get_string(0, 3), d.size, d.internal?
part = [buffer.slice(1, 2), 1][0].dup
buffer.set_string("xxx")
p part.get_string
buffer.free
200.times { [IO::Buffer.new(16), 1][0].dup }
GC.start
p d.get_string(0, 3), c.get_string(0, 3)
frozen = [IO::Buffer.new(4).freeze, 1][0]
p frozen.dup.frozen?, frozen.clone.frozen?, frozen.clone(freeze: false).frozen?

d, c = values[1].dup, values[1].clone
p d.equal?(values[1]), d.frozen?, d.message, d.class
p c.equal?(values[1]), c.frozen?, c.message
