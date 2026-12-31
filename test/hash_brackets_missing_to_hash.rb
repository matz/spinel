# Hash[*list] of one object whose to_hash an inherited method_missing answers.
class Base
  def method_missing(name, *) = name == :to_hash ? { a: 1 } : super
end
class Sub < Base; end

p Hash[*[Sub.new]]
p Hash[Sub.new]
