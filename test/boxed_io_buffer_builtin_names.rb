# IO::Buffer's &, |, ^, ~ and slice on a value that may hold another type:
# the buffer takes its own binding, the other values their builtin's.
m = IO::Buffer.for("\xaa\x55\x0f\xf0")
[IO::Buffer.new(4), 6, "hello", [1, 2, 3]].each do |b|
  r = []
  r << (b & m rescue $!.class)
  r << (b | m rescue $!.class)
  r << (b ^ m rescue $!.class)
  r << (~b rescue $!.class)
  r << (b.slice(1, 2) rescue $!.class)
  r << (b.slice(1) rescue $!.class)
  p r.map { |x| x.is_a?(IO::Buffer) ? [:buf, x.size] : x }
end
x = [IO::Buffer.new(2), 7][0]
y = ~x
p y.get_value(:U8, 0), (x | m).get_value(:U8, 1), x.slice(1).size
