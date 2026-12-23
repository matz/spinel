# Box::S is String here, though a class named S is opened elsewhere
class S; end
module Box; S = String; end
begin; Box::S.send(:private, :upcase); rescue NoMethodError; end
class B < String
  %w[upcase chomp].each do |m|
    if m.respond_to?(m)
      class_eval <<~RUBY, __FILE__, __LINE__ + 1
        def #{m}_x = "x"
      RUBY
    end
  end
end
p B.instance_methods(false).sort
