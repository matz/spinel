# A block whose value is a begin/ensure over a call no class answers,
# given to a method whose yield another block types as a scalar, raises
# NoMethodError where it runs, and its ensure runs.
class Foo; end
def try_n
  p yield
rescue NameError => e
  puts e.class
end
try_n { 1 }
try_n { begin; Foo.new.bar; ensure; nil; end }

def try_f
  p yield
rescue NameError => e
  puts e.class
end
try_f { 1.5 }
try_f { begin; Foo.new.bar; ensure; puts "ensured"; end }

def try_r
  p yield
rescue NameError => e
  puts e.class
end
try_r { 2 }
x = 0
try_r { begin; x += 1; Foo.new.bar; rescue ArgumentError; 3; ensure; x += 10; end }
p x
