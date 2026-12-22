# A guarded text that runs more than defs can change a later guard
class B < String
  %w[upcase chomp].each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        class ::String; private :chomp; end; def #{m}_x = 1
      RUBY
    end
  end
end
p B.instance_methods(false).sort
