# `private :==` in a reopened String beside Object.include: the
# RUBY_ENGINE comparison is a run-time call and raises NoMethodError.
module Empty; end
Object.include(Empty)
class String; private :==; end
begin
  p(RUBY_ENGINE == "__never__")
rescue NoMethodError => e
  puts "NoMethodError"
end
begin
  p("a" == "b")
rescue NoMethodError => e
  puts "NoMethodError"
end
