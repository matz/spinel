# attr_reader on String adds a method the list cannot know
begin; String.attr_reader(:foo); rescue NoMethodError; end
class B < String
  %w[foo chomp].each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        def #{m}_x = "x"
      RUBY
    end
  end
end
p B.instance_methods(false).sort
