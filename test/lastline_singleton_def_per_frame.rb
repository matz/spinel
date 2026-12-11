# $_ is a method frame's own, so a `def $_.m` at the top level and one in a
# method each define on the one object their own frame's $_ holds
class C; end
$_ = C.new
def $_.m = 1
p $_.m
def f
  $_ = C.new
  def $_.m = 2
  [$_.m, $_.class, [1].map { $_.m }]
end
p f
p $_.m
p $_.class
