# A module mixed into Module can hide a String method
module Hider; def hide(n) = private(n); end; class Module; include Hider; end; String.hide(:upcase)
class B < String
  %w[upcase chomp].each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        def #{m}_x = "x"
      RUBY
    end
  end
end
p B.instance_methods(false).sort
