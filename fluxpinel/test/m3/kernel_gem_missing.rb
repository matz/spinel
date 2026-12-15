# Kernel#gem of a gem that is not installed raises a LoadError
begin
  gem "no_such_gem_for_the_test"
rescue LoadError => e
  p e.class, e.class.ancestors.include?(LoadError), e.name
end
begin
  gem "no_such_gem_for_the_test", ">= 1.0"
rescue Gem::MissingSpecError => e
  p e.class
end
# the optional probe of a serializer
ok = begin
  gem "no_such_gem_for_the_test"
  require "no_such_gem_for_the_test"
  true
rescue LoadError
  false
end
p ok
p private_methods.include?(:gem)

# a gem whose library require finds is installed
p gem("json")
p(begin; gem "json"; require "json"; :both; rescue LoadError; :fallback; end)
[:sym, nil, 5].each do |v|
  gem v
rescue ArgumentError => e
  p e.message
end
