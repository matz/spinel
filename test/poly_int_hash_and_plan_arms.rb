class Object
  def compare_by_identity?; true; end
  def [](k); -999; end
  def fetch(k, d = 99); -888; end
end

class Box
  def self.fetch(k); k; end
  def [](k); k; end
  def fetch(k, d = 99); d; end
  def compare_by_identity?; true; end
  def strftime(fmt); 123; end
  def priority; "high"; end
end

h = { 1 => 42 }
k = [1, "a"][0]
arr = [h, Box.new]
p arr[0].compare_by_identity?
p arr[1].compare_by_identity?
p arr[0][k]
p arr[0].fetch(k, -1)
p arr[0].fetch([99, "b"][0], -1)

# 1-arg fetch miss on poly Hash receivers must not re-evaluate the key
keys = [99, "second", 1]
rc = [h, Box][0]
begin
  rc.fetch(keys.shift)
rescue KeyError => e
  p [e.key, e.receiver == h, keys]
end

skeys = ["missing", "second"]
sh = { "a" => 1 }
rs = [sh, Box.new][0]
begin
  rs.fetch(skeys.shift)
rescue KeyError => e
  p [e.key, e.receiver == sh, skeys]
end

t = [Box.new, Time.now][0]
p t.strftime("%Y")

b = [Box.new, "x"][0]
p b.priority
