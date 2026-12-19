S = Struct.new(:x)
class << S; alias saved []; end
class S
  flag = ARGV.empty?
  x = (flag && send(:private_class_method, :saved))
  p x
end
begin
  p S.saved(1)
rescue NoMethodError
  p :private
end
