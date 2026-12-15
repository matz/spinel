# A global whose only assignment is the value of raise holds nil, and the
# program builds.
begin
  $g = raise("x")
rescue => e
  p e.message
end
p $g
$h = raise("y") if ARGV.size > 9
p $h
def f = ($k = raise("z"))
begin
  f
rescue => e
  p e.message
end
p $k
begin
  begin
    raise "w"
  rescue
    $m = (raise)
  end
rescue => e
  p e.message
end
p $m
