# start_with? and end_with? leave a block unused, on a String and on a
# Symbol: a rest and a block forwarded to them on a value of either class
# is the blockless call, by each count of the rest.
def sw(t, *a, &b) = t.start_with?(*a, &b)
def ew(t, *a, &b) = t.end_with?(*a, &b)
def mk(i) = i == 0 ? "hello" : :hello
def show
  p yield
rescue => e
  puts "#{e.class}: #{e.message}"
end
show { sw(mk(0), "he") }
show { sw(mk(1), "x", "h") }
show { sw(mk(1), "e") { :unused } }
show { sw(mk(0)) }
show { ew(mk(0), "lo") { :unused } }
show { ew(mk(1), "x", "o") }
show { ew(mk(1)) { :unused } }
show { sw("abc", "b", "a") { :unused } }
show { ew("abc", "c") { :unused } }
show { "abc".start_with?("a") { :unused } }
show { :abc.end_with?("c") { :unused } }
def bare(t) = t.start_with?
show { bare(mk(1)) }
show { bare(mk(0)) }
show { bare(nil) }
show { ew(5) }
