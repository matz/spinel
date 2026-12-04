# A splat forwarded into String#delete! or squeeze!, which take any count
# of character sets and leave a block unused: the arms spread the splat,
# where the whole Array reached the set's slot and the C did not compile.

def try
  p yield
rescue ArgumentError => e
  puts "ArgumentError: #{e.message}"
end

def del(t, *a) = t.delete!(*a)
try { del("hello".dup, "l") }
try { del("hello".dup, "l", "lo") }
try { del("hello".dup, "z") }
try { del("hello".dup) }

def del_fwd(t, *a, &b) = t.delete!(*a, &b)
try { del_fwd("hello".dup, "el") }
try { del_fwd("hello".dup, "x") { |c| c } }

def sq(t, *a) = t.squeeze!(*a)
try { sq("aabbcc".dup) }
try { sq("aabbcc".dup, "b") }
try { sq("abc".dup) }
