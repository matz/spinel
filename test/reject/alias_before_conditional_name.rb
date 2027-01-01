# spinel: reject-unsupported: a def under a condition only the run time decides
class K
  def source = send(:__method__)
  alias pick source
  def pick = :later unless ARGV.empty?
end
p K.new.pick
