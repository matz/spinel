# A rest and a block forwarded to delete on a value of more than one class:
# an Array's and a Hash's delete call the block for what they miss, at
# their one count, and a String's leaves it unused at any count.
def del(t, *a, &b) = t.delete(*a, &b)
def mk(i) = [[3, 1, 2], { 3 => 4 }, "hello"][i]
def show
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
show { del(mk(0), 3) }
show { del(mk(1), 3) }
show { del(mk(2), "l") }
show { del(mk(2), "l", "lo") }
show { del(mk(0), 5) { |x| [:none, x] } }
show { del(mk(1), 5) { |x| [:none, x] } }
show { del(mk(2), "e") { |x| [:none, x] } }
show { del(mk(0), 1) { |x| [:none, x] } }
