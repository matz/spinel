class NoEql < String
  def eql?(o) = false
end
$n = 0
class YesEql < String
  def eql?(o) = ($n += 1; true)
  def hash = 1
end
class Plain < String; end

p [NoEql.new("a")].eql?([NoEql.new("a")])
p [YesEql.new("a")].eql?([YesEql.new("b")])
p [NoEql.new("a"), NoEql.new("a")].uniq.size
p({ NoEql.new("k") => 1 }[NoEql.new("k")])
$n = 0
p [YesEql.new("a"), YesEql.new("a")].uniq.size
p $n
$n = 0
p({ YesEql.new("a") => 1 }[YesEql.new("a")])
p $n
p({ YesEql.new("a") => 1 }.key?(YesEql.new("a")))
p NoEql.new("a").eql?(NoEql.new("a")), YesEql.new("a").eql?(YesEql.new("b"))
p [Plain.new("a"), Plain.new("a")].uniq.size
p({ Plain.new("k") => 1 }[Plain.new("k")])
p [Plain.new("a")].eql?([Plain.new("a")])
p ["a", "a"].uniq.size, { "k" => 1 }["k"]
s = NoEql.new("z")
p [s].eql?([s]), [s, s].uniq.size
