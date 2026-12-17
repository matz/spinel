# An exception built with a String read from a local that may hold
# another class keeps the String itself as its message, a NUL in it too.
class MyErr < StandardError; end
class MyErr2 < StandardError
  def initialize(m) = (@extra = 1; super)
end
class MyErr3 < StandardError
  attr_accessor :z
end
text = +"a\0b"
text = 5 if ARGV.size > 99
error = RuntimeError.new(text)
p error.message.equal?(text)
text << "c"
p error.message
e2 = MyErr.new(text)
p e2.message.equal?(text)
e3 = KeyError.new(text)
p e3.message.equal?(text)
e5 = MyErr3.new(text)
p e5.message.equal?(text)
p Marshal.dump([text, error]).unpack1("H*")
t3 = +"é\0msg"
t3 = { a: 1 } if ARGV.size > 99
e6 = RuntimeError.new(t3)
p Marshal.dump([e6, t3]).unpack1("H*")
other = +"plain"
other = nil if ARGV.size > 98
p RuntimeError.new(other).message.equal?(other)
other = nil if ARGV.size < 98
p RuntimeError.new(other).message
num = 7
num = "x" if ARGV.size > 98
p RuntimeError.new(num).message
p MyErr.new(num).message
p KeyError.new(nil).message
