require_relative "procblock"
fn = proc { |x, &b| b ? b.call(x) : x }
p ProcBlock.invoke(fn, 3, proc { |y| y * 5 })
p ProcBlock.invoke(fn, 3, nil)
begin
  ProcBlock.invoke(fn, 4, ->(y) { raise "failed" })
rescue RuntimeError => e
  p e.message
end
pair = ->(a, b, &blk) { blk.call(a + b) }
p ProcBlock.invoke(pair, 4, 6, ->(x) { x * 2 })
p ProcBlock.invoke(-> { :none }, nil)
begin
  ProcBlock.invoke(pair, 4, nil)
rescue ArgumentError => e
  p e.class
end
