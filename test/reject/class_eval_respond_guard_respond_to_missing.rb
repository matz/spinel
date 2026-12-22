class String; def respond_to_missing?(n, p = false) = n == :foo; end
class B < String
  L = %w[upcase foo].freeze
  L.each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        def #{m}(...) = to_str.#{m}(...)
      RUBY
    end
  end
end
p B.instance_methods(false).sort
