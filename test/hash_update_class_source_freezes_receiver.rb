class Source
  def self.to_hash
    $dst.freeze
    {a: 2}
  end
end
$dst = {a: 1}
begin
  $dst.update(Source) { |k, a, b| p [k, a, b]; b }
rescue FrozenError
  p :frozen
end
p $dst
