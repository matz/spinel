# A String method the program hides does not answer respond_to?
class String; private :upcase; end
class B < String
  L = %w[upcase chomp].freeze
  L.each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        def #{m}_x = "x"
      RUBY
    end
  end
end
p B.instance_methods(false).sort
