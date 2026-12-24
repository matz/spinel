# A yielder held in a box (a local a dead write widens) still converts
# to a Proc for a block argument.
p(Enumerator.new { |y| y = Class.new if ARGV.size > 99; [1, 2].map(&y) }.to_a)

e = Enumerator.new do |y|
  y = nil if ARGV.size > 99
  r = %w[a b].each(&y)
  y << r.size
end
p e.to_a
p e.next
