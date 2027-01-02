require_relative "cmpint"
big = 18_446_744_073_709_551_616
[1, -5, 0, big, -big, 1.5, -0.5, 0.0, "x", nil].each do |result|
  begin
    p CmpInt.sign(result, 1, "x")
  rescue ArgumentError => e
    p e.message
  end
end
[nil, 5, 2.5, :b, "x", true, big].each do |b|
  begin
    CmpInt.failed([], b)
  rescue ArgumentError => e
    p e.message
  end
end
[4611686018427387903, 4611686018427387904, -4611686018427387904, -4611686018427387905].each do |b|
  [-> { CmpInt.failed([], b) }, -> { CmpInt.sign(nil, [], b) }].each do |call|
    call.()
  rescue ArgumentError => e
    p e.message
  end
end
class Comparison
  def >(other) = false
  def <(other) = other == 0
end
p CmpInt.sign(Comparison.new, 1, 2)
