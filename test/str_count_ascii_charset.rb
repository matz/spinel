# spinel: share
p "あ,".count(",")
s = "aあ,é,bĀa" * 3
p s.count(",")
p s.count("a-z")
p s.count("^a")
p s.count("é")
p ("\u0080ÿ" * 5).count("\u0080-ÿ")
p s.count("Ā")
p s.count("é-Ā")
p s.count("a-z", "^a")
p s.count("aé", "éĀ")
p "".count("a")
p ("あ\0a\0" * 4).count("\0")
p "あ,a".b.count("^a")

begin
  p "a\xFF".count("a")
rescue ArgumentError => e
  puts e.message
end

p ("a" * 13 + "é").count("a")
p ("a" * 14 + "é").count("a")

begin
  p ("a" * 15 + "\xFF").count("a")
rescue ArgumentError => e
  puts e.message
end

p ("a" * 14 + "é").count("")
p ("a" * 14 + "é").count("aé", "^é")
p ("a" * 14 + "Ā").count("^\u0080-ÿ")
p ("a" * 16).force_encoding("US-ASCII").count("a")
