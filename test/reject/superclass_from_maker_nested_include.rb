# A superclass built by a method whose class block includes a module from
# another block.
module Named
  def name = "n"
end

def make
  k = Class.new
  k.class_eval { [1].each { include Named } }
  k
end

class S < make
end
p S.new.name
