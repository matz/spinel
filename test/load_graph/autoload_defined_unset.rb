# A file that does not define the constant its autoload names: the read
# raises NameError, and the name is not defined after it.
autoload :UnsetTop, File.join(__dir__, "autoload_defined_unset_lib")
class UnsetScope
  autoload :Leaf, File.join(__dir__, "autoload_defined_unset_leaf_lib")
end
begin
  UnsetTop
rescue NameError => e
  p e.message
end
p defined?(UnsetTop)
begin
  UnsetScope::Leaf
rescue NameError => e
  p e.message
end
p defined?(UnsetScope::Leaf)
