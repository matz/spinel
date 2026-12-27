# The value of a memo whose receiver is a list of statements in parentheses
# raises NoMethodError for a nil receiver, whatever kind the memo holds.
class Store
  def tags; @data; end
  def seed(a, b, c, d, e, f)
    @a = a; @b = b; @c = c; @d = d; @e = e; @f = f
  end
  def a; @a ||= (Object.new; tags).map { |x| x }; end
  def b; @b ||= (Object.new; tags).size; end
  def c; @c ||= (Object.new; tags).join(","); end
  def d; @d ||= (Object.new; tags).to_sym; end
  def e; @e ||= (Object.new; tags).group_by { |x| x }; end
  def f; @f ||= (Object.new; tags).fdiv(2); end
  def g; @a &&= (Object.new; tags).map { |x| x }; end
end
def try
  p yield
rescue NoMethodError => e
  puts e.message
end
s = Store.new
try { s.a }
try { s.b }
try { s.c }
try { s.d }
try { s.e }
try { s.f }
try { s.g }
s.seed([1], 2, "c", :d, { 1 => [1] }, 1.5)
try { s.a }
try { s.b }
try { s.c }
try { s.d }
try { s.e }
try { s.f }
try { s.g }
$g = nil
try { $g ||= (Object.new; [nil].first).map { |x| x } }
$g = [1] if ARGV.size > 9
l = nil
try { l ||= (Object.new; s.tags).map { |x| x } }
l = [3]
p l
