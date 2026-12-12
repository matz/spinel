class Object
  private :methods
  def self.reveal
    v = ARGV.empty? ? :public : :private
    send(v, :methods)
  end
end
Object.reveal
begin; p 1.methods.class; rescue NoMethodError => e; puts "NoMethodError"; end
