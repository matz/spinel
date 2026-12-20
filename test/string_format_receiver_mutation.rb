# spinel: gc-stress
# Read the original String after the argument has changed it, even if the
# argument also assigns another String to the slot.
$pattern = +"%p"
def pattern
  puts "format"
  $pattern
end
def change_pattern
  puts "argument"
  $pattern << "!"
  $pattern = +"other"
  GC.start
  nil
end
p pattern % change_pattern
p $pattern
$pattern = +"%p"
p $pattern % change_pattern

def fresh_pattern
  "%p".dup
end
def collect
  GC.start
  nil
end
p fresh_pattern % collect

# Even an argument with no side effects may raise before method lookup.
def invoke(formats, i, n)
  p formats[i] % (1 / n)
rescue => e
  p e.class
end
invoke(["%p"], 1, 0)
invoke(["%p"], 0, 1)
