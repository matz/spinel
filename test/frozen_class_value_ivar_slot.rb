class Holder
  @value = 1
  def self.value = @value
end
class Missing
end
k = ARGV.empty? ? Holder : Missing
k.freeze
begin
  p k.instance_variable_set(:@value, 2)
rescue FrozenError => e
  p e.receiver
end
p Holder.value
name = ARGV[1] || "@value"
begin
  p [k, Object.new].first.instance_variable_set(name, (p :rhs; 3))
rescue FrozenError => e
  p e.receiver
end
p Holder.value
begin
  p k.instance_variable_set(:@extra, 4)
rescue FrozenError => e
  p e.receiver
end
