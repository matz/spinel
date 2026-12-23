def f
  Integer.root(16)
rescue NoMethodError
  "nomethod"
end
p f
class << Integer
  alias_method :root, :sqrt
end
p f
