# public_send calls public methods only: a Kernel function (rand, format,
# Integer) is private, so public_send of one on self raises, naming the
# object it runs on, where the self's own public method of the name runs.
module M
  def draw(x) = public_send(:rand, x)
  def fmt = public_send(:format, "%d", 1)
  def conv = public_send(:Integer, "3")
end
class A; include M; end
class B
  include M
  def rand(x) = [:b_rand, x]
end
class C
  def draw(x) = public_send(:rand, x)
end
x = ARGV.empty? ? 1 : nil
[A.new, B.new].each do |o|
  [-> { o.draw(x) }, -> { o.draw(nil) }, -> { o.fmt }, -> { o.conv }].each do |f|
    p f.call
  rescue NoMethodError => e
    p [e.class, e.message, e.receiver.class]
  end
end
begin
  C.new.draw(x)
rescue NoMethodError => e
  p e.message
end
p rand(1), self.rand(1), send(:rand, 1)
