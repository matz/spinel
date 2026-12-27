# K.public_class_method and its kin named on a class from outside it, in the body of a loop, a branch or an
# iterator's block, take effect where they run and answer the class
class K; private_class_method :new; def self.f = 1; def g = 2; end
def try = yield
begin; p K.new.class; rescue NoMethodError => e; puts e.message; end
i = 0
until i == 2
  i += 1
  if i == 2
    K.public_class_method :new
  else
    K.private_class_method :f
  end
  begin; p K.f; rescue NoMethodError => e; puts e.message; end
end
p K.new.class
[1, 2].each_with_index do |v, j|
  begin
    p K.f
  rescue NoMethodError => e
    puts e.message
  end
  K.send(:public_class_method, "f")
  begin; p K.new.g; rescue NoMethodError => e; puts e.message; end
  K.class_eval { private :g }
end
p([1, 2].map { |v| K.private_class_method :f })
x = [1, 2].map { |v| K.private_class_method :f }
p x
p([1, 2].map { |v| v == 1 ? 0 : 1 })
begin; p K.f; rescue NoMethodError => e; puts e.message; end
r = if i == 2 then K.public_class_method :f end
p r, K.f
loop do
  K.private_class_method :new
  break
end
begin; p K.new.class; rescue NoMethodError => e; puts e.message; end
