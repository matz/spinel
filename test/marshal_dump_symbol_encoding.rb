# Marshal.dump writes a non-ASCII Symbol with its UTF-8 encoding ivar.
class Pt
  def initialize; @あ = 1; end
end
p Marshal.dump(:"あ").bytes
p Marshal.dump(:abc).bytes
p Marshal.dump("\xff".b.to_sym).bytes
p Marshal.dump([:"あ", "あ"]).bytes
p Marshal.dump([:"あ", :"あ", :a, :"い"]).bytes
p Marshal.dump(Pt.new).bytes
s = Marshal.load(Marshal.dump(:"あ"))
p s, s == :"あ", s.encoding
p Marshal.load(Marshal.dump([:"あ", :"あ", :a, :"い"]))
