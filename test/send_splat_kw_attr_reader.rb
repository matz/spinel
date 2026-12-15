class Box
  attr_accessor :size
  attr_reader :opt

  def initialize(size, opt = nil)
    @size = size
    @opt = opt
  end
end

class Other
  def size
    3
  end

  def opt
    9
  end
end

def call_send_empty_kw(o)
  args = []
  o.__send__(:size, *args, **{})
end

def call_direct_kw_splat(o, kw)
  o.size(**kw)
end

def call_direct_splat(o, args)
  o.size(*args)
end

def call_direct_kw(o)
  o.size(a: 1)
end

def call_direct_pos(o)
  o.size(1)
end

def call_opt_kw(o, kw)
  o.opt(**kw)
end

items = [Box.new(42), Other.new]
empty_args = []
empty_kw = {}

items.each do |o|
  puts call_send_empty_kw(o)
  puts call_direct_kw_splat(o, empty_kw)
  puts call_direct_splat(o, empty_args)
end

begin
  call_direct_kw_splat(items[0], { a: 1 })
rescue ArgumentError => e
  puts "kw: #{e.message}"
end

begin
  call_direct_splat(items[0], [1, 2])
rescue ArgumentError => e
  puts "splat: #{e.message}"
end

begin
  call_direct_kw(items[0])
rescue ArgumentError => e
  puts "static_kw: #{e.message}"
end

begin
  call_direct_pos(items[0])
rescue ArgumentError => e
  puts "static_pos: #{e.message}"
end

opts = [Box.new(1, nil), Box.new(2, 7), Other.new]
opts.each do |o|
  p call_opt_kw(o, empty_kw)
end
