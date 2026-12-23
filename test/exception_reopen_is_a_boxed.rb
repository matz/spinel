class LoadError
  def tag = "LE"
end
e = nil
begin
  raise LoadError, "m"
rescue LoadError => e
  p e.is_a?(LoadError), e.is_a?(ScriptError), e.kind_of?(LoadError), e.instance_of?(LoadError), e.class
  p e.tag
end
x = [LoadError.new("a"), 1, nil]
p x.map { |v| v.is_a?(LoadError) }
p x.map { |v| v.instance_of?(LoadError) }
class KeyError
  def tag = "KE"
end
k = [(begin; {}.fetch(:a); rescue KeyError => ke; ke; end), 2][0]
p k.is_a?(KeyError), k.is_a?(IndexError), k.instance_of?(KeyError), k.tag
