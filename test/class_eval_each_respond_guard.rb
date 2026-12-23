class SafeBuf < String
  UNSAFE = %w[capitalize chomp swapcase not_a_string_method].freeze

  UNSAFE.each do |unsafe_method|
    if unsafe_method.respond_to?(unsafe_method)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        def #{unsafe_method}(...)
          to_str.#{unsafe_method}(...)
        end

        def #{unsafe_method}!(...)
          @html_unsafe = true
          super
        end
      RUBY
    end
  end

  def html_unsafe? = @html_unsafe == true
end

b = SafeBuf.new("hello world")
p b.capitalize
p b.capitalize.class
p b.swapcase
p b.chomp("d")
p b.respond_to?(:not_a_string_method)
p SafeBuf.instance_methods(false).sort
p b.html_unsafe?
b.capitalize!
p b.html_unsafe?
p b

# a list with no name a String answers for defines nothing
class Bare < String
  %w[not_one nor_this].each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY
        def #{m}_x = "x"
      RUBY
    end
  end
end

p Bare.instance_methods(false)

# visibility and attr_* in a class of its own leave String's methods as they are
class Other
  attr_reader :q

  private

  def z = 1
end

class Kept < String
  %w[upcase].each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY
        def #{m}_x = #{m}
      RUBY
    end
  end
end

p Kept.instance_methods(false), Kept.new("a").upcase_x, Other.new.respond_to?(:z)
