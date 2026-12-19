class Keywords
  def initialize(values)
    @values = values
  end

  def to_hash(*)
    p :to_hash
    @values
  end
end

class Default
  def to_proc
    p :to_proc
    proc { 3 }
  end
end

def change(values)
  p :change
  values[:extra] = 4
  proc { 5 }
end

def capacity
  p :capacity
  "bad"
end

block = Default.new
begin
  Hash.new(**Keywords.new({extra: 1}), &block)
rescue => error
  p error.class
end

begin
  Hash.new(capacity: capacity, &block)
rescue => error
  p error.class
end

values = {capacity: 1}
p Hash.new(**Keywords.new(values), &change(values))[:missing]
p values

class Invalid
  def to_hash = nil
end

begin
  Hash.new(**Invalid.new, &change(values))
rescue TypeError => error
  p error.message
end
