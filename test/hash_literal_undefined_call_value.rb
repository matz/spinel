# A Hash literal whose value is a call of a name nothing defines, under a
# respond_to? guard, on a receiver of more than one class (#15455).
class Ser
  KEY = "_k"

  def self.ser(argument)
    if argument.respond_to?(:to_gid_uri)
      { KEY => argument.to_gid_uri }
    else
      "unsupported " + argument.class.name.to_s
    end
  end
end

puts Ser.ser(1)
puts Ser.ser("x")
puts Ser.ser(nil)
