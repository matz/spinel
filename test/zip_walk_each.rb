# filter_map walks an Array's own each
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end

class Array
  def each
    yield [5, 5]
    self
  end
end
def z1 = [1, 2].zip([1, 3]).filter_map { |x, y| x * y }
t { z1 }
def z2 = [1, 2].zip([1, 3]).sum { |x, y| x * y }
t { z2 }
