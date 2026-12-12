# A multiple assignment's, a rescue's and a for's $_ target writes its frame's
# own $_, as `$_ = x` there does: the method's, the class body's, the top
# level's
$_ = "top"
def m
  $_ = "before"
  $_, x = ["after", 1]
  p $_
  [1].each { $_, y = ["blk", 2] }
  p $_
end
m
p $_
$_, z = ["top2", 3]
p $_
def r
  begin
    raise "e"
  rescue => $_
  end
  p $_.class
end
r
def f
  for $_ in ["a", "b"]; end
  p $_
end
f
class K
  for $_ in [1, 2]; end
  p $_
  $_, = ["k"]
  p $_
end
p $_
class C
  $_ = "before"
  $_, x = ["after", 1]
  p $_
end
p $_
