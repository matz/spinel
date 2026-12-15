class BlkBox
  def initialize(tag)
    @tag = tag
  end

  def tag
    @tag
  end
end

class BlkSink
  def tag(*a, &b)
    b ? [a, b.call] : [a, nil]
  end
end

def clear_and_proc(a)
  a.clear
  -> { 0 }
end

def push_and_proc(a)
  a << 1
  -> { 0 }
end

empty_kw = {}
blk_items = [BlkBox.new(42), BlkSink.new]
b = blk_items[0]
s = blk_items[1]

poly_args1 = [1, "x"]
begin
  puts "blk_splat: #{b.tag(*poly_args1, &clear_and_proc(poly_args1))}"
rescue ArgumentError => e
  puts "blk_splat: #{e.message}"
end

poly_args2 = [1, "x"]
begin
  puts "blk_splat_kw: #{b.tag(*poly_args2, **empty_kw, &clear_and_proc(poly_args2))}"
rescue ArgumentError => e
  puts "blk_splat_kw: #{e.message}"
end

poly_empty = []
poly_empty << 1
poly_empty << "x"
poly_empty.clear
puts "blk_empty_splat: #{b.tag(*poly_empty, &push_and_proc(poly_empty))}"

poly_args3 = [1, "x"]
puts "blk_rest_splat: #{s.tag(*poly_args3, &clear_and_proc(poly_args3)).inspect}"
