# The class body's value is the loop's list
x = class B < String
  %w[upcase chomp].each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        def #{m}_x = 1
      RUBY
    end
  end
end
p x.class
