# Stores of a different element kind into an Array returned from a reopened
# Array method (copy, slice, range slice, self, or receiver-returning mutator)
# widen the caller's typed Array.

module ArrExt
  def ext_copy = dup
  def ext_head = slice(0, 2)
end

module Enumerable
  def enum_copy = dup
end

class UnrelatedHolder
  attr_reader :head
  def initialize
    @head = [10, 20]
  end
end

class Array
  include ArrExt

  def copy = dup
  def copy_clone = clone
  def copy_clone_unfrozen = clone(freeze: false)
  def head = slice(0, 2)
  def head_range = slice(0..1)
  def head_aref2 = self[0, 2]
  def head_arefr = self[0..1]
  def head_param_range(r) = self[r]
  def head_self = self
  def head_itself = itself
  def head_clear = clear
  def head_rev = reverse!
  def head_sort = sort!
  def head_rot = rotate!(1)
  def head_push = push(9)
  def head_lshift = self << 9
  def head_unshift = unshift(9)
  def head_concat = concat([9])
  def head_insert = insert(0, 9)
  def head_fill = fill(9)
  def head_replace = replace([9])
  def head_uniq = uniq!
  def head_each = each { |x| x }
  def head_tap = tap { |x| x }
  def head_select = select! { |x| x > 1 }
  def head_reject = reject! { |x| x < 2 }
  def head_keep = keep_if { |x| x > 0 }
  def head_delete = delete_if { |x| x < 0 }
  def head2 = head
  def head_loc
    r = slice(0, 2)
    r
  end
  def copy_with_blk
    yield
    dup
  end
  alias head_alias head
end

# Basic dup and slice
a = [1, 2, 3].head
a << "foo"
p a

b = [1].copy
b << "s"
p b

# Other copy and slice shapes
c1 = [1, 2].copy_clone
c1 << "c"
p c1

c2 = [1, 2].copy_clone_unfrozen
c2 << "u"
p c2

s1 = [1, 2, 3].head_range
s1 << "r"
p s1

s2 = [1, 2, 3].head_aref2
s2 << "a"
p s2

s3 = [1, 2, 3].head_arefr
s3 << "b"
p s3

rng = 0..1
s4 = [1, 2, 3].head_param_range(rng)
s4 << "p"
p s4

# Self and receiver-returning mutators
m1 = [1, 2].head_self
m1 << "x"
p m1

m2 = [1, 2].head_itself
m2 << "x"
p m2

m3 = [1, 2].head_clear
m3 << "x"
p m3

m4 = [1, 2, 3].head_rev
m4 << "x"
p m4

m5 = [3, 1, 2].head_sort
m5 << "x"
p m5

m6 = [1, 2, 3].head_rot
m6 << "x"
p m6

m7 = [1, 2].head_push
m7 << "x"
p m7

m8 = [1, 2].head_lshift
m8 << "x"
p m8

m9 = [1, 2].head_unshift
m9 << "x"
p m9

m10 = [1, 2].head_concat
m10 << "x"
p m10

m11 = [1, 2].head_insert
m11 << "x"
p m11

m12 = [1, 2].head_fill
m12 << "x"
p m12

m13 = [1, 2].head_replace
m13 << "x"
p m13

m14 = [1, 1, 2].head_uniq
m14 << "x"
p m14

# Block receiver-returning methods
b1 = [1, 2].head_each
b1 << "x"
p b1

b2 = [1, 2].head_tap
b2 << "x"
p b2

b3 = [1, 2, 3].head_select
b3 << "x"
p b3

b4 = [1, 2, 3].head_reject
b4 << "x"
p b4

b5 = [1, 2].head_keep
b5 << "x"
p b5

b6 = [1, 2].head_delete
b6 << "x"
p b6

# Index write, splice write, and direct call receivers (with unrelated holder)
uh = UnrelatedHolder.new
p uh.head

iw = [1, 2, 3].head
iw[0] = "z"
p iw

sw = [1, 2, 3].copy
sw[0..0] = ["z"]
p sw

d1 = [1, 2, 3]
d1.head_self << "d"
p d1

d2 = [1, 2, 3]
d2.head_self[0] = "e"
p d2

p([1, 2, 3].head << "f")
p([1, 2, 3].head_each << "g")

# Chained, local, alias, block method, included module, Enumerable
ch1 = [1, 2, 3].head2
ch1 << "c"
p ch1

ch2 = [1, 2, 3].head_loc
ch2 << "l"
p ch2

ch3 = [1, 2, 3].head_alias
ch3 << "a"
p ch3

ch4 = [1, 2].copy_with_blk { 1 }
ch4 << "b"
p ch4

em1 = [1, 2].ext_copy
em1 << "e"
p em1

em2 = [1, 2, 3].ext_head
em2 << "e"
p em2

en1 = [1, 2].enum_copy
en1 << "n"
p en1

# Float and String arrays
fa = [1.5, 2.5, 3.5].head
fa << "f"
p fa

sa = ["a", "b", "c"].copy
sa << 42
p sa

# Boxed parameter helpers
def poly_slice(x) = x.slice(0, 2)
def poly_dup(x) = x.dup
def poly_range(x) = x[0..1]
def poly_head(x) = x.head

poly_slice("abcd")
poly_dup("abcd")
poly_range("abcd")
poly_head(uh)

ps = poly_slice([1, 2, 3])
ps << "p"
p ps

pd = poly_dup([1, 2])
pd << "p"
p pd

pr = poly_range([1, 2, 3])
pr << "p"
p pr

ph = poly_head([1, 2, 3])
ph << "p"
p ph

# Prepend, top-level include, Object reopening, subclass override, slots, and ranges
module ArrPrep
  def prep_copy = dup
end

module TopArrMod
  def top_copy = dup
end
include TopArrMod

class Object
  def obj_copy = dup
end

class Array
  prepend ArrPrep

  def head_excl = slice(0...2)
  def head_endless = slice(1..)
  def head_beginless = slice(..1)
  def branch_copy(f) = f ? dup : slice(0, 2)
  def local_self
    x = self
    x.dup
  end
  def chained_copy = slice(0, 2).dup
end

class SubArr < Array
  def copy = [99]
end

CONST_ARR = [1, 2, 3]
$glob_arr = [1, 2, 3]

class IvarArrHolder
  def initialize
    @arr = [1, 2, 3]
  end
  def take_head
    r = @arr.head
    r << "iv"
    r
  end
end

orig = [1, 2]
cp = orig.copy
cp << "cp"
p [orig, cp]

p([1, 2, 3].prep_copy << "pr")
p([1, 2, 3].top_copy << "tp")
p([1, 2, 3].obj_copy << "ob")
p([1, 2, 3].head_excl << "ex")
p([1, 2, 3].head_endless << "en")
p([1, 2, 3].head_beginless << "bg")
p([1, 2, 3].branch_copy(true) << "bt")
p([1, 2, 3].branch_copy(false) << "bf")
p([1, 2, 3].local_self << "ls")
p([1, 2, 3].chained_copy << "ch")

r_const = CONST_ARR.head; r_const << "co"; p [CONST_ARR, r_const]
r_glob = $glob_arr.head; r_glob << "gl"; p [$glob_arr, r_glob]
p IvarArrHolder.new.take_head
p(Array.new(2, 1).head << "an")
p([[1, 2, 3]][0].head << "ns")
p SubArr.new([1, 2]).copy

