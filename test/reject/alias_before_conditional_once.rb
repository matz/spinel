# spinel: reject-unsupported: a def under a condition only the run time decides
$n = 0
class K
  def source = /#{$n += 1}/o
  alias pick source
  def pick = /later/ unless ARGV.empty?
end
k = K.new
p k.source
p k.pick
p $n
