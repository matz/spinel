class Base
  def self.def_delegators(acc, *names)
    puts "user def_delegators called"
  end
end
class K < Base
  def_delegators "@io", "size"
  def initialize; @io = [1,2,3]; end
  def size2 = 7
end
p K.new.size2
