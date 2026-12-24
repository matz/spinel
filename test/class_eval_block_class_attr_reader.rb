# a bare read of a class-side attr_accessor or attr_reader in a Proc that
# class_eval or instance_eval runs on the class is the class's
class Base
  class << self
    attr_accessor :cf
    attr_reader :ro
    def set = @ro = 4
  end
end
class Sub < Base; end
module Mo
  class << self
    attr_accessor :cf
  end
end
class Plain; end

def run(k, pr) = k.class_eval(&pr)
def iev(k, pr) = k.instance_eval(&pr)

run(Base, proc { self.cf = 1; set; p cf, ro })
run(Sub, proc { self.cf = 2; p cf, ro })
run(Mo, proc { self.cf = "mo"; p cf })
run(Base, proc { p [cf].map { |x| x + cf } })
iev(Base, proc { p cf })
begin
  run(Plain, proc { p cf })
rescue NameError => e
  puts e.class, e.message
end
begin
  proc { p cf }.call
rescue NameError => e
  puts e.message
end
cf = 9
run(Base, proc { p cf, self.cf })
begin
  run(Sub, proc { self.cf = 5; p self.cf, cf })
rescue NoMethodError => e
  puts e.message
end
