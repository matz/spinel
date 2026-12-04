# A reopened Hash's methods call Hash's own default, default_proc,
# transform_keys, transform_values, merge! and update on self, bare or as
# self.name (activesupport's slice! and symbolize_keys).
class Hash
  def d1 = self.default
  def d2 = default
  def dp = [default_proc.nil?, self.default_proc&.call({}, :k)]
  def symbolize_keys = transform_keys { |key| key.to_sym rescue key }
  def stringify_keys = self.transform_keys(&:to_s)
  def bump_values = transform_values { |v| v + 1 }
  def add_counts(other) = merge!(other) { |_k, a, b| a + b }
  def keep_max(other) = self.update(other) { |_k, a, b| [a, b].max }
end
h = Hash.new(7)
p h.default, h.d1, h.d2, h.dp
g = Hash.new { |_, k| k.to_s * 2 }
p g.d1, g.dp
p({ "a" => 1, b: 2 }.symbolize_keys)
p({ a: 1 }.stringify_keys)
p({ "a" => 1 }.bump_values)
c = { "a" => 1 }
r = c.add_counts({ "a" => 2, "b" => 5 })
p c, r.equal?(c)
s = { a: 1 }
s.keep_max({ a: 9, c: 2 })
p s
z = Hash.new(0)
z.add_counts({ z: 1 })
z.add_counts({ z: 1 })
p z, z[:none]
begin
  { "a" => 1 }.freeze.add_counts({ "a" => 1 })
rescue FrozenError => e
  p e.class
end
