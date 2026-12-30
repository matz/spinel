class Three
  include Enumerable
  def each
    yield 3
    yield 1
    yield 2
  end
end

sources = [[3, 1, 2], {c: 3, a: 1, b: 2}, (1..3), [3, 1, 2].each, Three.new]
sources.each do |src|
  [1, 2].each do |n|
    calls = 0
    p src.min(n) { calls += 1; break :min }, calls
    calls = 0
    p src.max(n) { calls += 1; break :max }, calls
  end
  # a count of 0 answers with no walk and no call of the block
  p src.min(0) { break :no }, src.max(0) { break :no }
  p src.min_by(0) { break :no }, src.max_by(0) { break :no }
end

p [3, 1, 2].min(0.0) { break :no }, (1..3).max(0.5) { break :no }

def leave = [[3, 1, 2].max(2) { return :returned }, :fell]
p leave
p catch(:t) { [3, 1, 2].min(2) { throw :t, :thrown } }
begin
  (1..3).max(2) { raise "failed" }
rescue RuntimeError => e
  p e.message
end

# the calls after a break are as before
p [3, 1, 2].min(2) { |a, b| a <=> b }, [3, 1, 2].max(2) { |a, b| a <=> b }
p %w[ccc a bbbb dd].min(3) { |a, b| a.size <=> b.size }
p %w[ccc a bbbb dd].max(3) { |a, b| a.size <=> b.size }
p (1..5).min_by(2) { -_1 }, Three.new.max_by(2) { -_1 }
