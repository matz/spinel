def nested(n)
  return 0 if n.zero?
  [n].map { |x| nested(x - 1) + 1 }.first
end

depth = [0].pack("J").bytesize == 8 ? 240 : 40
p Thread.new { nested(depth) }.value == depth
p Fiber.new { nested(depth) }.resume == depth
p Thread.new { Thread.new { nested(depth) }.value }.value == depth
