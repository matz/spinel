# x.include?(*list) of a boxed x, where a class of the program has an include? with a rest:
# a builtin's value took no arm of the call, and the C did not compile
class Own
  def include?(*a) = [:include?, a]
  def member?(*a, **k) = [:member?, a, k]
  def fetch(*a) = [:fetch, a]
  def count(*a) = [:count, a.size]
  def index(*a) = [:index, a]
  def join(*a) = [:join, a]
  def start_with?(*a) = [:start_with?, a]
end
def list(n) = (1..n).to_a
def words = %w[1 -].map(&:itself)
def try
  yield
rescue NoMethodError, ArgumentError, IndexError => e
  "#{e.class}: #{e.message}"
end
walked = []
e = Enumerator.new { |y| 3.times { |i| walked << i; y << i } }
values = [Own.new, [1, 5, 1], { 1 => 2 }, [1, 2].each, [3].each, e, 1..3, "1-", nil, 7]
values.each do |x|
  puts x.class
  p try { x.include?(*list(1)) } unless x.is_a?(String)
  p try { x.include?(*list(2)) }
  p try { x.member?(*list(1)) }
  p try { !x.member?(*list(1)) }
  p try { x.fetch(*list(1)) }
  p try { x.fetch(*list(2)) }
  p try { x.index(*words.last(1)) }
  p try { x.join(*words.last(1)) }
  p try { x.start_with?(*words) }
  next if x.is_a?(String)
  p try { x.count(*list(0)) }
  p try { x.count(*list(1)) }
end
p walked
# more than eight reach the program's method whole
o = values.first
p o.include?(*list(9)), o.fetch(*list(12)), o.count(*list(20)), o.member?(*list(9), k: 1)
