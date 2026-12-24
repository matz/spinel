class << Integer
  alias_method :root, :sqrt
end
p Integer.root(16)
k = [Integer].first
p k.root(64)
