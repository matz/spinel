# A rescue modifier whose fallback is a return, in value position
# (`x = e rescue return`): the return leaves the method.
def f
  x = Integer("oops") rescue return
  x
end
p f

def g(s)
  y = Integer(s) rescue (return :bad)
  y + 1
end
p g("4")
p g("z")

def h(a)
  z = (a.fetch(3) rescue (return "none"))
  z * 2
end
p h([1])
p h([1, 2, 3, 4])

def with_ensure(s)
  v = Integer(s) rescue (return "ensure ran: #{$!.class}")
  v
ensure
  puts "ensure"
end
p with_ensure("x")
p with_ensure("8")

def in_block(list)
  list.map { |s| Integer(s) rescue (return s) }
end
p in_block(%w[1 2])
p in_block(%w[1 q 3])

# the handler stack is left as it was: later rescues still catch
p f
begin
  raise ArgumentError, "later"
rescue => e
  p e.message
end
p $!
