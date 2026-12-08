# Code of the program's reached through a builtin, under a loop over
# 0...a.size: Comparable#== (for `o == nil` and `o != nil`) calls the
# receiver's <=>, and a Hash made by `Hash.new { }` through a constant
# naming Hash runs its block under `h[k] ||= v` and `h[k] &&= v`. Each pops
# two elements on its first pass, so the reads past the new end answer nil,
# both for `a.size.times { |i| }` and for `m = a.size; while i < m`.

class Cmp
  include Comparable
  def initialize(a) = @a = a
  def <=>(x) = (@a.pop(2) if @a.size == 4; nil)
end

HashClass = Hash
$shrunk = nil

def cmp_eq_times(a)
  o = Cmp.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; nils += 0 if o == nil }
  nils
end

def cmp_ne_times(a)
  o = Cmp.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; nils += 0 if o != nil }
  nils
end

def cmp_eq_while(a)
  o = Cmp.new(a)
  nils = 0
  m = a.size
  i = 0
  while i < m
    x = a[i]
    nils += 1 if x.nil?
    nils += 0 if o == nil
    i += 1
  end
  nils
end

def alias_orw_times(a)
  $shrunk = a
  h = HashClass.new { |hh, k| $shrunk.pop(2) if $shrunk.size == 4; nil }
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; h[i] ||= 1 }
  nils
end

def alias_andw_times(a)
  $shrunk = a
  h = HashClass.new { |hh, k| $shrunk.pop(2) if $shrunk.size == 4; 1 }
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; h[i] &&= 1 }
  nils
end

def alias_orw_while(a)
  $shrunk = a
  h = HashClass.new { |hh, k| $shrunk.pop(2) if $shrunk.size == 4; nil }
  nils = 0
  m = a.size
  i = 0
  while i < m
    x = a[i]
    nils += 1 if x.nil?
    h[i] ||= 1
    i += 1
  end
  nils
end

p cmp_eq_times([1, 2, 3, 4])
p cmp_ne_times([1, 2, 3, 4])
p cmp_eq_while([1, 2, 3, 4])
p alias_orw_times([1, 2, 3, 4])
p alias_andw_times([1, 2, 3, 4])
p alias_orw_while([1, 2, 3, 4])
