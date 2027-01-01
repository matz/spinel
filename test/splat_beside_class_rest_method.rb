# A splat handed on to a builtin beside a class method of the same name
# that takes a rest: the class keeps its list, every other value takes the
# builtin's own counts.
class Own
  def self.first(*a) = [:own, a]
  def self.last(*a) = [:own, a]
  def self.pop(*a) = [:own, a]
  def self.shift(*a) = [:own, a]
  def self.flatten(*a) = [:own, a]
  def self.at(*a) = [:own, a]
  def self.dig(*a) = [:own, a]
  def self.chomp(*a) = [:own, a]
  def self.center(*a) = [:own, a]
  def self.squeeze(*a) = [:own, a]
  def self.delete_suffix(*a) = [:own, a]
  def self.unpack(*a) = [:own, a]
  def self.round(*a) = [:own, a]
  def self.fdiv(*a) = [:own, a]
end

def answer
  p yield
rescue NoMethodError, ArgumentError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

def first_of(x, *a) = x.first(*a)
def last_of(x, *a) = x.last(*a)
def pop_of(x, *a) = x.pop(*a)
def shift_of(x, *a) = x.shift(*a)
def flatten_of(x, *a) = x.flatten(*a)
def at_of(x, *a) = x.at(*a)
def dig_of(x, *a) = x.dig(*a)

[[3, [4, [5]]], { a: [1] }, 7, Own].each do |x|
  [[], [1], [1, 2]].each do |a|
    answer { first_of(x, *a) }
    answer { last_of(x, *a) }
    answer { flatten_of(x, *a) }
    answer { at_of(x, *a) }
    answer { dig_of(x, *a) } unless a.empty? || x == 7
  end
end
[[], [1], [2]].each do |a|
  answer { pop_of([1, 2, 3], *a) }
  answer { shift_of([1, 2, 3], *a) }
  answer { pop_of(Own, *a) }
  answer { shift_of(Own, *a) }
end

def chomp_of(x, *a) = x.chomp(*a)
def center_of(x, *a) = x.center(*a)
def squeeze_of(x, *a) = x.squeeze(*a)
def suffix_of(x, *a) = x.delete_suffix(*a)
def unpack_of(x, *a) = x.unpack(*a)

["aabcc", Own, 7].each do |x|
  [[], ["c"]].each do |a|
    answer { chomp_of(x, *a) }
    answer { squeeze_of(x, *a) }
    answer { suffix_of(x, *a) }
  end
  [[], [9], [9, "-"]].each { |a| answer { center_of(x, *a) } }
  answer { unpack_of(x, "C*") }
end

def round_of(x, *a) = x.round(*a)
def fdiv_of(x, *a) = x.fdiv(*a)

[7.26, 7, Own, "s"].each do |x|
  [[], [1]].each { |a| answer { round_of(x, *a) } }
  answer { fdiv_of(x, 2) }
end
