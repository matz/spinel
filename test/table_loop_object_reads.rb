# A constant Hash of Arrays that a loop defines methods from may be read elsewhere, and
# iterated where the answer of the iteration is dropped.
class Read
  T = { a: [1], b: %w[x y] }
  T.each { |name, value| define_method(name) { value } }
  def self.list = T.each_with_index.map { |(k, v), i| [k, i] }
  def self.sizes = T.map { |k, v| v.size }
  def self.scan
    T.each_value { |v| p v } if T.size > 1
    T.each_key do |k|
      p k
    end
    1
  end
end
p Read.list, Read.sizes, Read.scan, Read.new.b, Read::T[:a], Read::T.keys

class Shown
  T_SHOWN = { a: [1], b: 2 }
  T_SHOWN.each { |name, value| define_method(name) { value } }
  def self.show
    T_SHOWN.each { |k, v| p k, v }
    T_SHOWN.each_pair do |k, v|
      p v
    end
    nil
  end
  def self.names = T_SHOWN.keys
end
Shown.show
p Shown.new.a, Shown.names

class Frozen
  T_FROZEN = { a: [1] }.freeze
  T_FROZEN.each { |name, value| define_method(name) { value } }
  def self.all = T_FROZEN.each { |k, v| v }
end
p Frozen.all, Frozen.new.a

class Twice
  T_TWICE = { a: [1], b: [2] }
  T_TWICE.each { |name, value| define_method(name) { value } }
  T_TWICE.each { |name, value| define_method("#{name}?") { !value.empty? } }
end
p Twice.new.a, Twice.new.b?
