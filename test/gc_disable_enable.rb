# GC.disable holds off the collections allocations run, and GC.enable lets
# them run again; each returns whether the collector was disabled before.
# GC.start collects while it is disabled.
p GC.disable, GC.disable, GC.enable, GC.enable

def churn(n)
  a = Array.new(3) { "" }
  n.times { |i| a[i % 3] = "s#{i}" * 10 }
  a.map(&:size)
end

def collected
  before = GC.count
  yield
  GC.count > before
end

GC.disable
p collected { churn(200_000) }
p collected { 200_000.times { |i| [i, i.to_s] } }
p collected { x = 1; 3_000.times { x = x * 3 % (2**4000) } }
p collected { GC.start }
p GC.enable
# (until one runs: the heap has grown)
p collected { before = GC.count; 200.times { churn(100_000) if GC.count == before } }

p Thread.new { GC.disable }.value
p collected { [1, 2].map { |t| Thread.new { churn(50_000) } }.each(&:join) }
g = GC
p g.enable, g.send(:disable)

begin
  raise "x"
rescue
  p "#{GC.enable}"
ensure
  p GC.enable
end
