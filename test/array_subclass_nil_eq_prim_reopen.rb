# spinel: share
# Reopening Symbol#== does not stop nil in an Array subclass variable
# from comparing equal to nil through super.

class Symbol
  def ==(o) = equal?(o)
end
class List < Array
  def ==(o) = super
end
class Sub < List
  def ==(o) = super
end
$l = List.new if ARGV.size > 9
$s = Sub.new if ARGV.size > 9
p [$l == nil, $l != nil, $l === nil, $s == nil, $s != nil, $s === nil]
a = [Sub.new]
p [a[3] == nil, a[3] != nil, a[3] === nil]
