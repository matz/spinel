# The ArgumentError of a Data.new with too many values is Kernel's raise, not the program's.
def raise(*a) = "mine #{a.size}"
M = Data.define(:a, :b) do
  def initialize(*rest, **kw) = super(**kw)
end
def t
  p yield
rescue ArgumentError => e
  puts "#{e.class}: #{e.message}"
end
t { M.new(1, 2, 3) }
t { M.new(1, 2) }
