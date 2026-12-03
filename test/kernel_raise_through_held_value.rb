# Kernel.raise through a Kernel value read out of a Hash or an Array
# with a value of another kind raises the exception, its own initialize
# run, as Kernel named directly does.
class E < StandardError
  def initialize(m = "a") = super("v1 " + m)
end
class F < StandardError
  def initialize(a, b) = super("#{a}-#{b}")
end
begin
  { k: Kernel, j: "x" }[:k].raise E
rescue => e
  p e.message
end
begin
  { k: Kernel, j: 1 }[:k].raise E, "b"
rescue => e
  p [e.class, e.message]
end
begin
  [Kernel, :s][0].raise E.new("c")
rescue => e
  p e.message
end
begin
  [Kernel, nil][0].raise ArgumentError, "d"
rescue => e
  p [e.class, e.message]
end
begin
  { k: Kernel, j: "x" }[:k].raise "e"
rescue => e
  p [e.class, e.message]
end
begin
  { k: Kernel, j: "x" }[:k].raise F.new(1, 2)
rescue => e
  p e.message
end
begin
  { k: Kernel, j: "x" }[:j].raise E
rescue NoMethodError => e
  p e.class
end
