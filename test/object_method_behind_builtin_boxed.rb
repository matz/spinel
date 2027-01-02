# A method Object gets from the program stands behind the builtin of its name, for a value an Array holds
class Ow; end
module Mz; def take(*a) = [:mz, a]; end
Ow.send(:include, Mz)
module Mc; def key(*a) = [:mc, a]; end
module Md; include Mc; end
include Md
class Object
  def value?(*a) = [:o, a]
  def update(*a) = [:o, a]
  def invert(*a) = [:o, a]
  def each_entry(*a) = [:o, a]
end

V = [5, 2.5, { 1 => 2 }, [7, 2], "s", nil, Ow.new]
B = [2]
V.each do |v|
  p v.key(2), v.key(*B), v.value?(2), v.value?(*B), v.invert
end
p V[0].key(*[2, 3]), V[2].dup.update({ 3 => 4 }), V[1].update({ 3 => 4 })
begin
  V[2].key(*[2, 3])
rescue ArgumentError => e
  puts e.message
end

# A call without a block whose builtin form is an Enumerator, a Hash or an error
class Object
  def transform_values(*a) = [:o, a]
  def transform_keys(*a) = [:o, a]
  def fetch_values(*a) = [:o, a]
  def each_with_object(*a) = [:o, a]
  def deconstruct_keys(*a) = [:o, a]
  def slice_when(*a) = [:o, a]
  def chunk_while(*a) = [:o, a]
end

W = [5, 2.5, { 1 => 2 }, [3, 1]]
p W[0].transform_values, W[1].transform_keys, W[0].fetch_values, W[0].each_with_object(1)
p W[0].deconstruct_keys(1), W[1].deconstruct_keys(nil), W[0].slice_when
p W[2].transform_values { |x| x + 1 }, W[3].each_with_object([]) { |x, m| m << x }
begin
  W[3].slice_when
rescue ArgumentError => e
  puts e.message
end
p((W[3].chunk_while rescue $!.class))

# A class of the program that has the name, beside an Array
class Cw; def chunk_while(*a) = [:cw, a]; end
p [1, Cw.new, [3, 1]].map { |x| x.chunk_while rescue $!.class }

# cycle without a block, and fetch_values without keys, keep the builtin form they have without Object's method
class Object
  def cycle(*a) = [:o, a]
end
Y = [[1, 2], 5, { a: 1 }, 2..3]
p Y[0].cycle.first(3), Y[0].cycle(2).to_a, Y[1].cycle, Y[1].cycle(2), Y[2].cycle.first(2), Y[3].cycle.first(3)
p Y[2].fetch_values, Y[0].fetch_values, Y[1].fetch_values

# The same calls through &., a break from the block of transform_keys, and a count the builtin does not take
p Y[2]&.fetch_values, Y[1]&.fetch_values, Y[2]&.transform_values, Y[2]&.transform_keys, Y[1]&.transform_keys, Y[2]&.cycle(1), nil&.cycle
K = [{ a: 9 }]
p Y[2].transform_keys(*K[0, 0]) { |x| break [:b, x] }, Y[2].transform_keys(*K) { |x, y| break [:b, x] }, Y[1].transform_keys(*K) { |x| break [:b, x] }
class Object; def sum(x = 7) = [:o, x]; end
class Cs; def self.sum(*a) = [:cs, a]; def sum = :own; end
Z = [2..3, [7, 2], 5, Cs.new, Cs]
Z.each { |v| p((v.sum(1, 2) { |x| x } rescue $!.class), (v.sum(1) { |x| x } rescue $!.class)) }

# a transform_keys block that ends in break or return, by the kind of key
def ret_sym(h) = h.transform_keys { return :r }
def ret_str(h) = h.transform_keys { |k| return k }
def ret_int(h) = h.transform_keys { |k| return k }
def ret_flt(h) = h.transform_keys { return :r }
def ret_mix(h) = h.transform_keys { |k| return k }
p({ a: 1 }.transform_keys { break :stop }, { a: 1 }.transform_keys { |k| break k }, ret_sym({ a: 1 }))
p({ "a" => 1 }.transform_keys { break :stop }, { "a" => 1 }.transform_keys { |k| break k }, ret_str({ "a" => 1 }))
p({ 1 => 2 }.transform_keys { break :stop }, { 1 => 2 }.transform_keys { |k| break k }, ret_int({ 1 => 2 }))
p({ 1.5 => 2 }.transform_keys { break :stop }, { 1.5 => 2 }.transform_keys { |k| break k }, ret_flt({ 1.5 => 2 }))
p({ 1 => 2, "b" => :c }.transform_keys { break :stop }, { 1 => 2, "b" => :c }.transform_keys { |k| break k }, ret_mix({ 1 => 2, "b" => :c }))
