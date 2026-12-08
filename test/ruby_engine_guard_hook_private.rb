# An included hook makes String#== private in a class_eval block: the
# RUBY_ENGINE comparison is a run-time call and raises NoMethodError.
module Hook
  def self.included(base)
    base.class_eval { private :== }
  end
end
class String; include Hook; end
begin
  p(RUBY_ENGINE == "__never__")
rescue NoMethodError
  puts "NoMethodError"
end
