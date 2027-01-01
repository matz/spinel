# x.sub(pat) { |m| } where x is a String or an object whose class has its own method of the name
class Marker
  def sub(a) = [:sub, a, yield(1)]
  def gsub(a) = [:gsub, a, yield([2])]
  def sub!(a) = [:sub!, a, yield(:s)]
  def gsub!(a) = [:gsub!, a, yield(nil)]
end
def once(x) = x.sub("b") { |m| m * 2 }
def all(x) = x.gsub(/b/) { |m| m.to_s + "!" }
def once!(x) = x.sub!("b") { |m| m.inspect }
def all!(x) = x.gsub!(/b/) { |m| m.inspect }
p once("abcb"), once(Marker.new)
p all("abcb"), all(Marker.new)
p once!(+"abcb"), once!(Marker.new)
p all!(+"abcb"), all!(Marker.new)
p all!(+"xyz")
