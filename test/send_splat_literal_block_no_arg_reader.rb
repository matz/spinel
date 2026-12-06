# o.send(*a) { } on a receiver of two classes reaching a reader that takes
# no argument: the block is left unused.
def call(o, *a) = o.send(*a) { }
p call("s", :size)
p call([1], :size)
p call("st", :length)
p call([1, 2], :length)
p call([7], :first)
p call([7, 8], :first, 1)
p call("", :empty?)
p call([1], :empty?)
p call("s", :upcase)
begin
  call("s", :size, 1)
rescue ArgumentError => e
  puts e.message
end
begin
  call("s", :first)
rescue NoMethodError => e
  puts e.message
end
