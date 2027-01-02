# spinel: int64
# random/formatter over bytes a class gives: the values are CRuby's
require "random/formatter"

class Counter
  include Random::Formatter
  attr_reader :log
  def initialize
    @i = 0
    @log = []
  end
  def bytes(n)
    @log << n
    (0...n).map { @i = (@i * 73 + 41) & 255 }.pack("C*")
  end
end

g = Counter.new
p g.hex, g.hex(5), g.hex(nil), g.hex(0), g.hex(2.9)
p g.base64, g.base64(5), g.urlsafe_base64(10), g.urlsafe_base64(1, true), g.random_bytes(4).bytes
p g.uuid, g.uuid_v4
p g.log

g = Counter.new
[nil, 0, -3, 5, 1, 1000, 2**40, 2**70, 1.5, -1.5, 0.0, 1..6, 1...1, 1.0..2.0, 1.0...2.0, -2..0, 6..1,
 2**40..2**41].each { |a| p g.random_number(a) }
p g.rand, g.rand(7), g.random_number
p g.log
[false, "a"].each do |a|
  g.random_number(a)
rescue ArgumentError => e
  puts e.message
end
[(..3), (3..)].each do |a|
  g.random_number(a)
rescue Errno::EDOM
  puts "EDOM"
end

g = Counter.new
p g.alphanumeric, g.alphanumeric(nil), g.alphanumeric(40), g.alphanumeric(0), g.alphanumeric(-1), g.alphanumeric(3.7)
p g.alphanumeric(9, chars: ["x", "y", "z"]), g.alphanumeric(5, chars: ["ab", "cd"]), g.alphanumeric(6, chars: [1, 2])
p g.log

p g.uuid_v7.size, g.uuid_v7[14], g.uuid_v7(extra_timestamp_bits: 12)[14]
p g.uuid_v7(extra_timestamp_bits: 5)[14]
begin
  g.uuid_v7(extra_timestamp_bits: 13)
rescue ArgumentError => e
  puts e.message
end
