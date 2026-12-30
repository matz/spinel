# A delegator advertises implicit conversions through respond_to_missing?.
class Wrapper
  def initialize(value) = @value = value
  def respond_to_missing?(name, priv = false) = @value.respond_to?(name, priv)
  def method_missing(name, *args) = @value.public_send(name, *args)
end

n = Wrapper.new(3)
p [1, 2, 3, 4].first(n), [1, 2, 3, 4][n], "a" * n, [n].pack("N")
p Array.new(n, 0), "abcd"[n], 1 << n, 255.digits(Wrapper.new(16))
s = Wrapper.new("abc")
p "x" + s, File.basename(s), ["a", s].join("-")
a, b = Wrapper.new([1, 2])
p a, b
p({ x: 1 }.merge(Wrapper.new({ y: 2 })))

class Path
  def to_path = "a/b"
end
p File.basename(Wrapper.new(Path.new))

class Refuse
  def method_missing(name, *) = raise("asked for #{name}")
  def respond_to_missing?(name, priv = false) = false
end
[-> { [1, 2].first(Refuse.new) }, -> { "x" + Refuse.new }].each do |convert|
  convert.call
rescue TypeError => e
  puts e.message
end
