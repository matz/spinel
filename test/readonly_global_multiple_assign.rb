# A read-only global as a multiple assignment's target raises NameError at its
# own place: after the value and the targets before it. $LOAD_PATH and
# $LOADED_FEATURES are read-only too.
def t
  yield
  puts "no raise"
rescue NameError => e
  p e.class, e.message, e.name
end
t { $$, x = 1, 2 }
x = y = 0
t { x, $$, y = 1, 2, 3 }
p x, y
t { x, *$$ = 5, 6 }
p x
t { *x, $$ = 7, 8, 9 }
p x
t { (x, $$), y = [1, 2], 3 }
p x, y
t { $LOAD_PATH = ["/nowhere"] }
t { $: = (puts "value"; 1) }
t { $LOADED_FEATURES += [1] }
t { $" ||= [1] }
t { $" &&= [1] }
t { $-I, x = 3, 4 }
t { x = [1, 2]; $LOAD_PATH, y = x }
p $LOAD_PATH.class, $LOADED_FEATURES.class
[1].each { |i| t { $$ = i } }
