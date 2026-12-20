# spinel: gc-stress
# Keep the receiver's String, or its nil, across a change to the global.
def replace_pattern
  $pattern << "!"
  $pattern = +"new %p"
  GC.start
  [42, nil].first
end
$pattern = +"%p"
p $pattern % replace_pattern
p $pattern

def install_pattern
  $pattern = +"new %p"
  7
end
$pattern = ["%p"][4]
begin
  p $pattern % install_pattern
rescue NoMethodError => e
  p e.class
end
p $pattern

def invoke(pattern, n)
  p pattern % (1 / n)
rescue => e
  p e.class
end
invoke(nil, 0)
invoke("%p", 1)
