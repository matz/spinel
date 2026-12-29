# A super into String's each_line or lines that hands on keywords, a rest or a block.
def error
  yield
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end

class Bare < String
  def each_line(**k, &b) = super
  def lines(**opts) = super
end
class Dots < String
  def each_line(...) = super
  def lines(...) = super(...)
end
class Written < String
  def each_line(*a, **k, &b) = super(*a, **k, &b)
  def lines(*a, **k) = super(*a, **k)
end
class Anonymous < String
  def each_line(*, **, &) = super(*, **, &)
  def lines(*, **) = super
end
class Yields < String
  def lines(&b) = super
end
class Named < String
  def lines(&b) = super(chomp: true, &b)
end
class Beside < String
  def each_line(**k, &b) = super(chomp: true, **k, &b)
end

text = "ab\ncb\n"
Bare.new(text).each_line { |l| p l }
Bare.new(text).each_line(chomp: true) { |l| p l }
p Bare.new(text).lines, Bare.new(text).lines(chomp: true)
error { Bare.new(text).each_line(chop: true) { |l| p l } }
error { Bare.new(text).lines(chomp: true, a: 1, b: 2) }

Dots.new(text).each_line { |l| p l }
Dots.new(text).each_line("b") { |l| p l }
Dots.new(text).each_line("b", chomp: true) { |l| p l }
p Dots.new(text).lines, Dots.new(text).lines("b"), Dots.new(text).lines(chomp: true)

Written.new(text).each_line { |l| p l }
Written.new(text).each_line("b", chomp: true) { |l| p l }
p Written.new(text).lines("b"), Written.new(text).lines("b", chomp: true)

Anonymous.new(text).each_line(chomp: true) { |l| p l }
Anonymous.new(text).each_line("b") { |l| p l }
p Anonymous.new(text).lines, Anonymous.new(text).lines("b", chomp: true)

p Yields.new(text).lines
r = Yields.new(text).lines { |l| p l }
p r, r.class
p Yields.new(text).lines { |l| break l }
p Named.new(text).lines
Named.new(text).lines { |l| p l }

Beside.new(text).each_line { |l| p l }
Beside.new(text).each_line(chomp: false) { |l| p l }
