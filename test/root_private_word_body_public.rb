# A `public` word that a method body runs before the call opens the name again
class Object
  private :methods
  def self.reveal
    public :methods
    0
  end
end
begin
  Object.reveal
rescue NameError
end
begin; p 1.methods.class; rescue NoMethodError; puts "NME"; end
