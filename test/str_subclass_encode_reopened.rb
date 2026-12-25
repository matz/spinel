# a program's own String#encode answers for a String subclass too
class String
  alias old_encode encode
  def encode(*) = "ro"
end
class Buf < String; end
p Buf.new("a").encode, Buf.new("a").encode.class
p "plain".encode
