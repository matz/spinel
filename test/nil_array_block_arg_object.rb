# In a block, a call on a nil Array with a `&` argument that holds an object
# with to_proc raises NoMethodError once to_proc has run.
class K
  attr_reader :a

  def set = @a = [1, 2]
end

class Conv
  def to_proc
    puts "to_proc"
    proc { |v| v > 1 }
  end
end

def make_conv
  puts "make_conv"
  Conv.new
end

def try
  yield
rescue NoMethodError => e
  e.message
end

[true, false].each do |s|
  k = K.new
  k.set if s
  x = k.a
  obj = Conv.new
  p try { x.select(&obj) }
  p try { x.map(&obj) }
  p try { x.reject(&obj) }
  p try { x.partition(&obj) }
  p try { x.map(&make_conv) }
  p try { k.a.select(&obj) }
end

# a boxed local that is nil: NoMethodError after to_proc too
class Key
  def to_proc
    puts "key"
    proc { |v| -v }
  end
end

bx = [nil, [3, 1, 2]]
[0, 1].each do |i|
  x = bx[i]
  obj = Conv.new
  key = Key.new
  p try { x.map(&obj) }
  p try { x.sort_by(&key) }
  p try { x.each(&obj) }
  p try { x.collect(&obj) }
  p try { x.find_all(&obj) }
  p try { x.sum(&key) }
  p try { x.select(&obj) }
end
