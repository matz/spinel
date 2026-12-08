# A nil test of a program's object -- `!o`, `o.nil?`, `o != nil` -- calls
# the object's own method when its class defines one, and that method can
# shrink the array a loop over 0...a.size walks. Each pops two elements on
# its first pass, so the reads past the new end answer nil, both for
# `a.size.times { |i| }` and for `m = a.size; while i < m`.

class Bang
  def initialize(a) = @a = a
  def ! = (@a.pop(2) if @a.size == 4; false)
end

class BangLoop
  def initialize(a) = @a = a
  def ! = (@a.size == 4 ? (@a.pop(2); true) : false)
end

class NilP
  def initialize(a) = @a = a
  def nil? = (@a.pop(2) if @a.size == 4; false)
end

class Ne
  def initialize(a) = @a = a
  def !=(x) = (@a.pop(2) if @a.size == 4; false)
end

def bang_if_times(a)
  o = Bang.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; nils += 0 if !o }
  nils
end

def bang_unless_times(a)
  o = Bang.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; nils += 0 unless !o }
  nils
end

def bang_ternary_times(a)
  o = Bang.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; nils += (!o ? 0 : 0) }
  nils
end

def bang_and_times(a)
  o = Bang.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; nils += 0 if i >= 0 && !o }
  nils
end

def bang_while_times(a)
  o = BangLoop.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; nils += 0 while !o }
  nils
end

def nilp_times(a)
  o = NilP.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; nils += 0 if o.nil? }
  nils
end

def ne_times(a)
  o = Ne.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; nils += 0 if o != nil }
  nils
end

def bang_if_while(a)
  o = Bang.new(a)
  nils = 0
  m = a.size
  i = 0
  while i < m
    x = a[i]
    nils += 1 if x.nil?
    nils += 0 if !o
    i += 1
  end
  nils
end

def nilp_while(a)
  o = NilP.new(a)
  nils = 0
  m = a.size
  i = 0
  while i < m
    x = a[i]
    nils += 1 if x.nil?
    nils += 0 if o.nil?
    i += 1
  end
  nils
end

def ne_while(a)
  o = Ne.new(a)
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

p bang_if_times([1, 2, 3, 4])
p bang_unless_times([1, 2, 3, 4])
p bang_ternary_times([1, 2, 3, 4])
p bang_and_times([1, 2, 3, 4])
p bang_while_times([1, 2, 3, 4])
p nilp_times([1, 2, 3, 4])
p ne_times([1, 2, 3, 4])
p bang_if_while([1, 2, 3, 4])
p nilp_while([1, 2, 3, 4])
p ne_while([1, 2, 3, 4])
