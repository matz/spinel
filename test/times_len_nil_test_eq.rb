# `o == nil` and `o != nil` (BasicObject#!= answers through ==) call the
# object's own == when its class defines one, and that method can shrink
# the array a loop over 0...a.size walks. It pops two elements on its first
# pass, so the reads past the new end answer nil. Kept apart from a class
# defining != so that `o != nil` reaches == alone.

class Eq
  def initialize(a) = @a = a
  def ==(x) = (@a.pop(2) if @a.size == 4; false)
end

def eq_times(a)
  o = Eq.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; nils += 0 if o == nil }
  nils
end

def ne_times(a)
  o = Eq.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; nils += 0 if o != nil }
  nils
end

def eq_while(a)
  o = Eq.new(a)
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

def ne_while(a)
  o = Eq.new(a)
  nils = 0
  m = a.size
  i = 0
  while i < m
    x = a[i]
    nils += 1 if x.nil?
    nils += 0 if o != nil
    i += 1
  end
  nils
end

p eq_times([1, 2, 3, 4])
p ne_times([1, 2, 3, 4])
p eq_while([1, 2, 3, 4])
p ne_while([1, 2, 3, 4])
