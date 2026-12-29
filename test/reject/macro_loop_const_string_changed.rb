# A class method's loop hands a String to a constant, and a call the compiler
# leaves as written changes it there: the method's name would be the old text.
class Base
  def self.change = STORED.replace("changed")

  def self.make
    [+"old"].each do |s|
      const_set(:STORED, s)
      change
      define_method(s.to_sym) { 1 }
    end
  end
  make
end
p Base.instance_methods(false)
