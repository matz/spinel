# A method of Class can hide a String method
class Class; def hide(n) = private(n); end; String.hide(:upcase)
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
