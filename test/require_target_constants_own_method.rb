# A required path that calls the program's own String method on a constant names the file of that method's value;
# one that calls another method is known at compile time
class String
  def capitalize = "mine"
end
require_relative "fixtures/require_target_constants_changed/name_mine"
p require_relative("fixtures/require_target_constants_changed/name_" + RUBY_ENGINE.capitalize)
p require_relative("fixtures/require_target_constants_changed/" + (RUBY_ENGINE.size > 99 ? "none" : "kept"))
