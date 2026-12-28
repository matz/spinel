# spinel: not-cruby -- the spinel-native FFI DSL; the .expected is authored
# An ffi_func is its module's singleton method, so the module's own singleton
# methods reach it by a bare call or on self, as the ffi gem's
# attach_function does. Only `M.name` did: the others raised NoMethodError.
module Counter
  ffi_source <<~C
    #include <stdint.h>
    static int count;
    int counter_add(int by) { return count += by; }
    int counter_now(void) { return count; }
    int64_t counter_sum(const int64_t *list, int size) { int64_t sum = 0; while (size--) sum += *list++; return sum; }
    const char *counter_name(void) { return "counter"; }
    int own(void) { return 1; }
    int counter_apply(int (*f)(int), int x) { return f(x); }
  C
  ffi_callback :step, [:int], :int
  ffi_func :counter_add, [:int], :int
  ffi_func :counter_now, [], :int
  ffi_func :counter_sum, %i[int_array int], :int64
  ffi_func :counter_name, [], :str
  ffi_func :own, [], :int
  ffi_func :counter_apply, %i[step int], :int
  attach_function :sleep, :counter_add, [:int], :int
  ffi_struct :Point, [[:x, :int]]
  ffi_buffer :cell, 8
  ffi_write_i32 :set_cell, 0
  ffi_read_i32 :get_cell, 0

  def self.add(by) = counter_add(by)
  def self.add_on_self(by) = self.counter_add(by)
  def self.twice(by)
    2.times { counter_add(by) }
    counter_now
  end
  def self.sum(list) = counter_sum(list, list.length)
  def self.label = "#{counter_name}: #{counter_now}"
  def self.double(x) = x * 2
  def self.apply(x) = counter_apply(method(:double), x)
  def self.nap = sleep(100)

  def self.point(value)
    p = Point_new()
    Point_set_x(p, value)
    self.Point_get_x(p)
  end

  def self.keep(value)
    set_cell(cell, value)
    get_cell(cell) + 1
  end

  # The module's own method comes first.
  def self.own = 2
  def self.which = own

  class << self
    def reset = counter_add(-counter_now)
  end
end

module Outer
  module Inner
    ffi_func :abs, [:int], :int
    def self.far(x) = abs(x) + 1
  end
end

# A module that declares nothing keeps the program's own method.
def counter_now = "mine"

module Other
  def self.now = counter_now
end

puts Counter.add(3)
puts Counter.add_on_self(4)
puts Counter.twice(5)
puts Counter.sum([1, 2, 3])
puts Counter.label
puts Counter.apply(21)
puts Counter.nap
puts Counter.keep(41)
puts Counter.point(9)
puts Counter.which
puts Counter.reset
puts Outer::Inner.far(-6)
puts Other.now
