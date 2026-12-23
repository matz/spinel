# A Hash method called on an instance variable that holds no Hash yet (nil)
# raises NoMethodError under the name as written, whatever the key and
# value kinds: [] answered nil for a Hash of mixed values, and key?, store,
# ||= and key read the NULL.

class Table
  def fill = (@h = {a: {b: 1}, "c" => 2})
  def read = @h[:a]
  def read_str = @h["c"]
  def read_with(k) = @h[k]
  def fetch_it = @h.fetch(:a)
  def fetch_or = @h.fetch(:z, 0)
  def key_p = @h.key?(:a)
  def has_key_p = @h.has_key?(:a)
  def member_p = @h.member?(:a)
  def include_p = @h.include?(:a)
  def dig1 = @h.dig(:a)
  def dig2 = @h.dig(:a, :b)
  def values = @h.values_at(:a)
  def write = (@h[:a] = 2)
  def store_it = @h.store(:a, 3)
  def or_write = (@h[:q] ||= 4)
  def remove = @h.delete(:a)
  def key_of = @h.key(2)
end

class Counts
  def fill = (@h = {"a" => 1})
  def read = @h["a"]
  def key_p = @h.key?("a")
  def remove = @h.delete("a")
end

t = Table.new
%i[read read_str fetch_it fetch_or key_p has_key_p member_p include_p dig1 dig2 values write store_it or_write remove key_of].each do |m|
  begin
    p t.send(m)
  rescue NoMethodError => e
    puts "#{m}: #{e.message}"
  end
end
begin
  p t.read_with(:a)
rescue NoMethodError => e
  puts "read_with: #{e.message}"
end
n = Counts.new
%i[read key_p remove].each do |m|
  begin
    p n.send(m)
  rescue NoMethodError => e
    puts "counts #{m}: #{e.message}"
  end
end

t.fill
p t.read, t.read_str, t.read_with("c"), t.fetch_or, t.member_p, t.dig2, t.key_of
n.fill
p n.read, n.key_p, n.remove
