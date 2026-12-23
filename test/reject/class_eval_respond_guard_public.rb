# public makes a private method answer respond_to?
class Object; public :puts; end
class B < String
  %w[puts chomp].each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        def #{m}_x = "x"
      RUBY
    end
  end
end
p B.instance_methods(false).sort
