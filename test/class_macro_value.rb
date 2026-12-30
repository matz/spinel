# A macro of the class called for its value: what it defines is made, and the
# value is its answer
class Model
  def self.field(name)
    puts "field #{name}"
    attr_accessor name
    name
  end
  def self.attr_reader(*names)
    puts "readers #{names}"
    super
  end
  def self.attr_writer(*names)
    super
    nil
  end
  made = field :id
  p made
  read = attr_reader :a, :b
  p read
  private(*read)
  private field(:secret)
end
begin
  class Late
    def self.attr_writer(*names)
      super
      nil
    end
    private attr_writer(:w)
  end
rescue TypeError => e
  p e.message, Late.instance_methods(false)
end
m = Model.new
m.id = 3
p m.id
%i[a b secret].each do |n|
  p m.public_send(n)
rescue NoMethodError => e
  puts e.message
end
m.secret = 1
p Model.private_instance_methods(false).sort

# an accessor of a macro, its visibility decided at run time
class Cond
  def self.field(name) = attr_accessor(name)
  field :v
  if ENV["NOPE"]
    private :v=
  else
    private :v
  end
end
p Cond.private_instance_methods(false), Cond.instance_methods(false)

# an accessor named by a run-time word
class Pick
  attr_accessor :a, :b
  def self.pick = ENV["NOPE"] ? :a : :b=
  private pick
end
p Pick.private_instance_methods(false), Pick.instance_methods(false).sort
