class Object
  def compare_by_identity?; true; end
  def [](k); -999; end
  def fetch(k, d = 99); -888; end
end

class Box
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

t = [Box.new, Time.now][0]
p t.strftime("%Y")

b = [Box.new, "x"][0]
p b.priority
