S = Struct.new(:x)
class << S; alias saved []; end
class S
  send(:private_class_method, :saved) if ARGV.empty?
end
class << S; alias saved []; end
p S.respond_to?(:saved)
begin
  p S.saved(1)
rescue NoMethodError
  p :private
end
