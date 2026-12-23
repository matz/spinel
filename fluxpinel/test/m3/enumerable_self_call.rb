# A method of Enumerable called with no receiver, in a method of a class that
# includes Enumerable or of a class or module that extends it.
module Enumerable
  def m_all = all? { |x| x > 0 }
  def m_all0 = all?
  def m_any = any?
  def m_chain = chain([9]).to_a
  def m_chunk = chunk(&:odd?).to_a
  def m_chunk_while = chunk_while { |a, b| a < b }.to_a
  def m_collect = collect { |x| x * 2 }
  def m_collect0 = collect.to_a
  def m_concat = collect_concat { |x| [x, x] }
  def m_compact = compact
  def m_count = count
  def m_count1 = count(1)
  def m_cycle = cycle(1).to_a
  def m_detect = detect { |x| x == 1 }
  def m_drop = drop(1)
  def m_drop_while = drop_while { |x| x > 2 }
  def m_each_cons = each_cons(2).to_a
  def m_each_entry = each_entry.to_a
  def m_each_slice = each_slice(2).to_a
  def m_each_with_index = each_with_index.to_a
  def m_ewo = each_with_object([]) { |x, a| a << x }
  def m_entries = entries
  def m_filter = filter { |x| x.odd? }
  def m_filter_map = filter_map { |x| x if x.odd? }
  def m_find = find { |x| x == 1 }
  def m_find_all = find_all(&:odd?)
  def m_find_index = find_index(1)
  def m_first = first
  def m_first1 = first(1)
  def m_firstp = first()
  def m_flat_map = flat_map { |x| [x] }
  def m_grep = grep(1..2)
  def m_grep_v = grep_v(1..2)
  def m_group_by = group_by(&:odd?)
  def m_include = include?(1)
  def m_inject = inject(:+)
  def m_inject_b = inject { |a, b| a + b }
  def m_lazy = lazy.map { |x| x + 1 }.to_a
  def m_map = map { |x| x + 1 }
  def m_max = max
  def m_max_by = max_by { |x| -x }
  def m_member = member?(3)
  def m_min = min
  def m_min2 = min(2)
  def m_min_by = min_by { |x| -x }
  def m_minmax = minmax
  def m_minmax_by = minmax_by { |x| -x }
  def m_none = none?
  def m_one = one?
  def m_partition = partition(&:odd?)
  def m_reduce = reduce(0, :+)
  def m_reject = reject(&:odd?)
  def m_reverse_each = reverse_each.to_a
  def m_select = select(&:odd?)
  def m_slice_after = slice_after(1).to_a
  def m_slice_before = slice_before(1).to_a
  def m_slice_when = slice_when { |a, b| a > b }.to_a
  def m_sort = sort
  def m_sort_by = sort_by { |x| -x }
  def m_sum = sum
  def m_take = take(2)
  def m_take_while = take_while { |x| x > 2 }
  def m_tally = tally
  def m_to_a = to_a
  def m_to_h = map { |x| [x, x] }.to_h
  def m_to_h_b = to_h { |x| [x, x] }
  def m_to_set = to_set.size
  def m_uniq = uniq
  def m_zip = zip([4, 5, 6])
  def m_zip_b = zip([4, 5, 6]) { |a| print a }
end
NAMES = Enumerable.instance_methods(false).grep(/\Am_/).sort
def run(obj)
  NAMES.each do |n|
    begin
      r = obj.send(n)
      r = r.to_a if r.class.name == "Enumerator::Chain"
      puts "#{n} #{r.inspect}"
    rescue => e
      puts "#{n} #{e.class} #{e.message[0, 80]}"
    end
  end
end
class Shelf
  include Enumerable
  def initialize(a = [3, 1, 2]) = @a = a
  def each
    @a.each { |x| yield x }
    self
  end
  def inspect = "Shelf"
end
puts "== instance"
run Shelf.new
class Mm < Shelf
  def method_missing(n, *a, &b) = n.start_with?("zz") ? 1 : super
  def respond_to_missing?(n, p = false) = n.start_with?("zz") || super
end
puts "== beside method_missing"
run Mm.new
module Own
  extend Enumerable
  def self.each
    [3, 1, 2].each { |x| yield x }
    self
  end
  def self.inspect = "Own"
end
puts "== extend module"
run Own
class Kl
  class << self
    include Enumerable
    def each
      [3, 1, 2].each { |x| yield x }
      self
    end
    def inspect = "Kl"
  end
end
puts "== singleton include"
run Kl
o = Object.new
o.extend(Enumerable)
def o.each
  [3, 1, 2].each { |x| yield x }
  self
end
def o.inspect = "o"
puts "== extended object"
run o
# a method the class undefines is not there with no receiver either
def u(n)
  puts "#{n} #{yield.inspect}"
rescue NameError => e
  puts "#{n} #{e.class}"
end
class Undefines
  include Enumerable
  def each = yield(1)
  undef_method :first
  undef to_a
  def a = first
  def b = to_a
  def c = count
end
class Under < Undefines
  def d = first
end
class Missing < Undefines
  def method_missing(n, *a) = [:mm, n]
  def respond_to_missing?(*) = true
  def e = first
end
u(:undef_method) { Undefines.new.a }
u(:undef) { Undefines.new.b }
u(:other) { Undefines.new.c }
u(:subclass) { Under.new.d }
u(:method_missing) { Missing.new.e }
o = Object.new
def o.each = yield(2)
o.extend(Enumerable)
def o.f = first
u(:extended) { o.f }
class << o
  undef_method :first
end
u(:singleton_undef) { o.f }
# a BasicObject, and lazy with a receiver of a module that extends Enumerable
class Basic < BasicObject
  include ::Enumerable
  def each
    yield 3
    yield 1
  end
  def a = first
  def b = include?(1)
  def c = map { |x| x * 2 }
  def d = sort
  def e = nope
end
u(:basic) { b = Basic.new; [b.a, b.b, b.c, b.d] }
u(:basic_miss) { Basic.new.e }
u(:lazy_receiver) { Own.lazy.map { |x| x * 2 }.to_a }
# an each with no end stops early
class Endless
  include Enumerable
  def each
    i = 0
    loop { yield i += 1 }
  end
  def a = first
  def b = first(3)
  def c = take(2)
  def d = find { |x| x > 4 }
  def e = include?(5)
  def g = member?(2)
  def h = lazy.map { |x| x * 2 }.first(2)
end
%i[a b c d e g h].each { |m| u(m) { Endless.new.public_send(m) } }
module EndlessModule
  extend Enumerable
  def self.each
    i = 0
    loop { yield i += 1 }
  end
  def self.all = [first, first(2), take(1), find { |x| x > 2 }, include?(3), lazy.first(1)]
end
u(:module) { EndlessModule.all }
