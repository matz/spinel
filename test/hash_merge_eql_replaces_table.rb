class HostileKey
  def hash
    91
  end
  def eql?(other)
    $counter += 1
    raise "escaped" if $counter > 75
    $dst.clear
    $dst[HostileKey.new] = 2
    false
  end
end
$counter = 0
$dst = {HostileKey.new => 1}
begin
  $dst.update({HostileKey.new => 2}) { |k, a, b| a + b }
rescue RuntimeError => e
  p e.message
end
p $counter
