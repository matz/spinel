# Keywords given to a method of a builtin that takes one operand are a Hash, where the receiver may also be an instance
# of a class whose method of the name takes keywords
class Own
  def include?(*a, **k) = [:include?, a, k]
  def member?(*a, **k) = [:member?, a, k]
  def key?(*a, **k) = [:key?, a, k]
  def has_key?(*a, **k) = [:has_key?, a, k]
  def fetch(*a, **k) = [:fetch, a, k]
  def cover?(*a, **k) = [:cover?, a, k]
  def intersect?(*a, **k) = [:intersect?, a, k]
  def gcd(*a, **k) = [:gcd, a, k]
  def lcm(*a, **k) = [:lcm, a, k]
end

def try
  p yield
rescue NoMethodError, TypeError, KeyError => e
  puts(e.is_a?(KeyError) ? "KeyError" : "refused")
end

def say(v)
  puts "say #{v}"
  v
end

def all(x)
  try { x.include?(k: 1) }
  try { x.member?(k: 1) }
  try { x.key?(k: 1) }
  try { x.has_key?(k: 1) }
  try { x.fetch(k: 1) }
  try { x.cover?(k: 1) }
  try { x.intersect?(k: 1) }
  try { x.gcd(k: 1) }
  try { x.lcm(k: 1) }
  try { x.include?(k: say(1)) }
  try { x.include?(k: [1, "s"], j: "t") }
  try { x.include?("s" => 2) }
end

[Own.new, [{ k: 1 }, 2], [{ k: [1, "s"], j: "t" }, { "s" => 2 }], { { k: 1 } => :found }, 1..5, 4, "s"].each { |x| all(x) }
