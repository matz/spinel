# A String-named send mixes a module in like a Symbol-named one
module M; def respond_to?(*) = false; end
send("include", M)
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
