# A module included under another name is still mixed in
module Me; def respond_to?(*) = false; end; Other = Me; include Other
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
