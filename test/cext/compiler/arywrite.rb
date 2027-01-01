require_relative "arywrite"
held = [10, 20]
p AryWrite.change(7) { held }
p held
words = %w[one two]
p AryWrite.change("w") { words }
p words
p AryWrite.change(0.5) { [1.5, 2.5] }
p AryWrite.change(:s) { %i[a b] }
p AryWrite.pop { [1].drop(1) }
p AryWrite.store(4, 7) { [1, 2] }
p AryWrite.store(-1, 8) { [1, 2] }
def raised
  yield
rescue StandardError => e
  p [e.class, e.message]
end
raised { AryWrite.store(-9, 1) { [1, 2] } }
raised { AryWrite.change(1) { [1, 2].freeze } }
raised { AryWrite.pop { %w[a].freeze } }
raised { AryWrite.store(0, 1) { [1].freeze } }
[[:a, :b], [:c]].each { |list| p AryWrite.change(:d) { list } }
p AryWrite.change("x") { [1, "b"] }
a = AryWrite.store(0, 2) { [1.5] }
p [a, a[0].class]
b = AryWrite.push(2) { [1.5] }
p [b, b[1].class]
big = (1 << 60) + 1
c = AryWrite.store(0, big) { [1.5] }
p [c, c[0] == big, c[0].class]
d = AryWrite.push(big) { [1.5] }
p [d, d[1] == big, d[1].class]
