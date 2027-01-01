# A module's own `find` and the like make a call with a block on an unsettled receiver test for the module. Where the
# receiver turns out to be an Array of one kind, the call answers what the Array's own method does. (The names sent at run
# time are what settles these receivers late.)
module Tags
  def self.find(name = nil) = block_given? ? yield(name) : [name]
  def self.detect(name = nil) = block_given? ? [yield(name)] : name
  def self.min_by = [yield(1)]
  def self.sum = yield(2).to_s
  def self.count = yield(3).to_s
  def self.any? = yield(4) ? "some" : "none"
  def self.select = yield(5) ? "kept" : nil
  def self.partition = yield(6) ? "in" : "out"
end

class Ed
  def paths = "/a,/b"
  def go(sym, x) = send(sym, x)
  def strs(name) = pick_strs(self, name)
  def ints(name) = pick_ints(self, name)
  def floats(name) = pick_floats(self, name)
  def others(name) = pick_others(self, name)
end

def pick_strs(editor, name)
  c = editor.paths.to_s.split(",").flat_map { |d| [d + "/" + name, d] }
  c += ["zzz"]
  a = c.find { |p| p.size > 3 }
  b = c.find { |p| p.size > 30 }
  d = c.detect { |p| p.start_with?("z") }
  [a, b, d, a ? a.upcase : "none"]
end

def pick_ints(editor, name)
  c = editor.paths.to_s.split(",").flat_map { |d| [d.size, name.size] }
  c += [40]
  a = c.find { |n| n > 30 }
  b = c.find { |n| n > 300 }
  [a, b, a ? a + 1 : 0]
end

def pick_floats(editor, name)
  c = editor.paths.to_s.split(",").flat_map { |d| [d.size * 0.5, name.size / 4.0] }
  c += [4.5]
  a = c.find { |f| f > 1.0 }
  [a, c.find { |f| f > 100.0 }, a ? a * 2 : 0.0]
end

def pick_others(editor, name)
  c = editor.paths.to_s.split(",").flat_map { |d| [d + "/" + name, d] }
  c += ["zzz"]
  [c.min_by { |p| -p.size }, c.sum { |p| p.size }, c.count { |p| p.size > 2 }, c.any? { |p| p.empty? },
   c.select { |p| p.size > 3 }, c.partition { |p| p.size > 3 }]
end

e = Ed.new
p e.go(:strs, "q"), e.go(:ints, "qq"), e.go(:floats, "qqq"), e.go(:others, "qqqq")

# the module itself, and an Array beside it
def ask(x) = x.find { |v| v.nil? || v == "b" }
p ask(Tags), ask(%w[a b]), ask([1, "b"]), Tags.find("a"), Tags.find("a") { |x| x * 2 }
p Tags.detect(1) { |x| x + 1 }, Tags.min_by { |x| x }, Tags.sum { |x| x }, Tags.count { |x| x }
p Tags.any? { |x| x }, Tags.select { |x| x }, Tags.partition { |x| !x }
