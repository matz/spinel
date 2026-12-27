# A call named as a Kernel function, with more arguments than it takes, on a
# receiver nothing is known of (a dataset's `select` of six columns): Kernel
# itself may be the receiver, whose call raises ArgumentError. It was refused.
class Table
  def select(*cols) = cols
end
KEEP = []
def keep(&b) = KEEP << b
keep { |x| p x.select(1, 2, 3, 4, 5, 6) }
KEEP[0].call(Table.new)
begin
  KEEP[0].call(Kernel)
rescue ArgumentError => e
  puts e.message
end
class Loader
  def load(a, b, c) = [a, b, c]
  def Integer(a, b, c) = a + b + c
end
keep { |x| p x.load(1, 2, 3), x.Integer(1, 2, 3) }
KEEP[1].call(Loader.new)
begin
  KEEP[1].call(Kernel)
rescue ArgumentError => e
  puts e.message
end
