# A class, module or `class << x` body has its own $_, as a method has: it
# starts nil, its blocks share it, and it does not reach the top level's
class D; end
$_ = "top"
class X
  p $_
  $_ = "x"
  [1].each { p $_ }
  def self.k = $_
  class << self
    p $_
    $_ = "s"
  end
  p $_
end
class Z
  $_ = D.new
  def $_.m = 1
  p $_.m
end
module M; $_ = "m"; p $_; end
class X; p $_; end
p $_
p X.k
