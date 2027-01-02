# spinel: share
# nil in a typed variable of an exception subclass whose == calls super must
# not answer as plain nil when Object#== is reopened (otherwise nil == nil
# becomes true instead of calling Object#==).

class Object
  def ==(o) = !nil? && 5.equal?(o)
end
class S < StandardError
  def ==(o) = super
end
$g = S.new("a") if ARGV.size > 9
a = [S.new("a")]
p $g == nil, $g != nil, a[3] == nil, a[3] != nil
s = S.new("a")
p s == S.new("a"), s == s, s == 5
