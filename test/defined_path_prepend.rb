module M
  X = 5
end
class K
  prepend M
end
p defined?(K::X)
p(defined?(K::X) ? K::X : :none)
