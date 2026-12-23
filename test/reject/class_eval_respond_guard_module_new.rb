# A Module.new block may be mixed into String
class Holder; M = Module.new do def respond_to?(*) = false end; String.include(M); end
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
