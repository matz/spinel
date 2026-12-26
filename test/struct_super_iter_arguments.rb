# A bare super in a Struct's own each or each_pair passes the method's arguments on, of which Struct's takes none
def t(n)
  puts "#{n}: #{yield.inspect}"
rescue ArgumentError => e
  puts "#{n}: #{e.message}"
end
A = Struct.new(:a, :b) do
  def each(x) = super
  def each_pair(x, y = 2) = super
end
s = A.new(1, 2)
t("required") { s.each(5) }
t("required, block") { s.each(5) { |v| p v } }
t("optional") { s.each_pair(5) }
B = Struct.new(:a, :b) do
  def each(*args) = super
  def each_pair(**opts) = super
end
s = B.new(1, 2)
t("splat, none") { s.each.to_a }
t("splat, one") { s.each(1) }
t("splat, two, block") { s.each(1, 2) { |v| p v } }
r = []
t("splat, none, block") { s.each { |v| r << v } }
p r
t("keywords, none") { s.each_pair.to_a }
t("keywords, one") { s.each_pair(k: 1) }
C = Struct.new(:a, :b) do
  def each(&blk) = super
  def each_pair(x) = super(x)
end
s = C.new(1, 2)
t("block parameter") { s.each { |v| p v } }
t("block parameter, none") { s.each.to_a }
t("explicit") { s.each_pair(3) }
D = Struct.new(:a, :b) do
  def each(x = nil)
    puts "in each"
    super()
  end
  def each_pair(n)
    puts "before #{n}"
    super
  ensure
    puts "after"
  end
end
s = D.new(1, 2)
t("empty parentheses") { s.each(4) { |v| p v } }
t("ensure") { s.each_pair(6) { |v| p v } }
