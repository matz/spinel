class Other
  def initialize_clone(original)
    # A computed dup must not require compilation of this hook.
    proc {}.ruby2_keywords
  end
end

v = Other.new
name = ("du" + "p").to_sym
other = name
p v.send(name).equal?(v), other
p v.public_send("cl" + "ass")

begin
  v.send("clone".upcase)
rescue NoMethodError => e
  p e.class
end
