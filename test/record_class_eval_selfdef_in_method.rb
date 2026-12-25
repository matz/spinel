P = Struct.new(:a)
def setup
  P.class_eval do
    def self.q = :q
  end
end
p P.respond_to?(:q)
p defined?(P.q)
begin; P.q; rescue NoMethodError; puts "NME"; end
setup
p P.respond_to?(:q)
p P.q
