# An eval of a literal that defines something
eval "def respond_to?(*) = false"
class B < String
  %w[tap chomp].each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        def #{m}_x = "x"
      RUBY
    end
  end
end
p B.instance_methods(false).sort
