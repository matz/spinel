class Object; private :methods; end
o = Object.new
begin; o.methods; rescue NoMethodError; puts "NME"; end
class Object; public :methods; end
p o.methods.class
