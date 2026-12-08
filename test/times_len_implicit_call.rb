# A loop over 0...a.size reads a[i] in range only while nothing in it can
# shrink a. A method of the program's that the code does not name -- an
# interpolation's to_s, a when's ===, coerce of a number operator's
# argument, a multiple assignment's to_ary, the operator of an op-assign, a
# Hash's default proc under h[k] += 1 -- is such a call, both for
# `a.size.times { |i| }` and for `m = a.size; while i < m`. Each pops two
# elements on its first pass, so the reads past the new end answer nil.

class Interp
  def initialize(a) = @a = a
  def to_s = (@a.pop(2) if @a.size == 4; "p")
end

class When
  def initialize(a) = @a = a
  def ===(o) = (@a.pop(2) if @a.size == 4; false)
end

class Coerce
  def initialize(a) = @a = a
  def coerce(n) = (@a.pop(2) if @a.size == 4; [n, 0])
end

class Ary
  def initialize(a) = @a = a
  def to_ary = (@a.pop(2) if @a.size == 4; [1, 2])
end

class Attr
  def initialize(a) = @a = a
  def v = 0
  def v=(x)
    @a.pop(2) if @a.size == 4
  end
end

class Plus
  def initialize(a) = @a = a
  def +(o) = (@a.pop(2) if @a.size == 4; self)
end

class IvarPlus
  def initialize(a) = (@a = a; @p = Plus.new(a))
  def run
    nils = 0
    @a.size.times do |i|
      nils += 1 if @a[i].nil?
      @p += 1
    end
    nils
  end
end

def times_interp(a)
  o = Interp.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; "#{o}" }
  nils
end

def while_interp(a)
  o = Interp.new(a)
  nils = 0
  m = a.size
  i = 0
  while i < m
    x = a[i]
    nils += 1 if x.nil?
    "#{o}"
    i += 1
  end
  nils
end

def times_when(a)
  o = When.new(a)
  nils = 0
  a.size.times do |i|
    x = a[i]
    nils += 1 if x.nil?
    case 3
    when o then nils += 100
    end
  end
  nils
end

def while_when(a)
  o = When.new(a)
  nils = 0
  m = a.size
  i = 0
  while i < m
    x = a[i]
    nils += 1 if x.nil?
    case 3
    when o then nils += 100
    end
    i += 1
  end
  nils
end

def times_coerce(a)
  o = Coerce.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; 1 + o }
  nils
end

def while_coerce(a)
  o = Coerce.new(a)
  nils = 0
  m = a.size
  i = 0
  while i < m
    x = a[i]
    nils += 1 if x.nil?
    1 + o
    i += 1
  end
  nils
end

def times_masgn(a)
  o = Ary.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; u, w = o }
  nils
end

def times_attr_opw(a)
  o = Attr.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; o.v += 1 }
  nils
end

def times_local_opw(a)
  o = Plus.new(a)
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; o += 1 }
  nils
end

def while_local_opw(a)
  o = Plus.new(a)
  nils = 0
  m = a.size
  i = 0
  while i < m
    x = a[i]
    nils += 1 if x.nil?
    o += 1
    i += 1
  end
  nils
end

def times_hash_default(a)
  h = Hash.new { |hh, k| a.pop(2) if a.size == 4; hh[k] = 0 }
  nils = 0
  a.size.times { |i| x = a[i]; nils += 1 if x.nil?; h[i] += 1 }
  nils
end

def while_hash_default(a)
  h = Hash.new { |hh, k| a.pop(2) if a.size == 4; hh[k] = 0 }
  nils = 0
  m = a.size
  i = 0
  while i < m
    x = a[i]
    nils += 1 if x.nil?
    h[i] += 1
    i += 1
  end
  nils
end

def times_last_value(a)
  o = Plus.new(a)
  last = -1
  a.size.times { |i| last = a[i]; o += 1 }
  last.inspect
end

p times_interp([1, 2, 3, 4])
p while_interp([1, 2, 3, 4])
p times_when([1, 2, 3, 4])
p while_when([1, 2, 3, 4])
p times_coerce([1, 2, 3, 4])
p while_coerce([1, 2, 3, 4])
p times_masgn([1, 2, 3, 4])
p times_attr_opw([1, 2, 3, 4])
p times_local_opw([1, 2, 3, 4])
p while_local_opw([1, 2, 3, 4])
p IvarPlus.new([1, 2, 3, 4]).run
p times_hash_default([1, 2, 3, 4])
p while_hash_default([1, 2, 3, 4])
p times_last_value([1, 2, 3, 4])
