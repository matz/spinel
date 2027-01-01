# a zip walk beside builtin methods made private or undefined, and a + of nil's
def t
  p yield
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end

class Range
  private :sum
  undef_method :map
end
t { [1, 2].zip([1, 3]).map { |x, y| x * y } }
t { [1, 2].zip([1, 3]).sum { |x, y| x * y } }

W = [1, 2, 3]
class NilClass
  def +(o)
    W.clear
    o
  end
end
t { W.zip([3]).map { |x, y| y + x } }
