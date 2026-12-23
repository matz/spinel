# methods that a Time subclass defines: super reaches Time's, and Hash keys use the class's hash and eql?
def t; p yield; rescue Exception => e; puts "#{e.class}: #{e.message}"; end

class Shown < Time
  def to_s = "<#{super}>"
  def inspect = "[#{super}]"
  def strftime(f) = "s" + super
  def year = super + 1
  def hash = super
  def eql?(o) = super
  def ==(o) = super
  def <=>(o) = super
  def +(o) = super
end
x = Shown.at(0).utc
t { x.to_s }
t { "#{x}" }
t { x.inspect }
t { x }
t { [x.strftime("%Y"), x.year, (x + 1).to_i] }
t { [x.hash == Time.at(0).hash, x.eql?(Time.at(0)), x == Time.at(0), x <=> Time.at(1)] }
t { {x => 1}[Shown.at(0)] }

class Same < Time
  def eql?(o) = true
  def hash = 1
end
a, b = Same.at(1), Same.at(2)
t { [{a => 1}[b], [a, b].uniq.size, ([a] & [b]).size] }
t { [[a].hash == [b].hash, [a].eql?([b])] }

class BigHash < Time
  def hash = 1180591620717411303424
end
t { {BigHash.at(1) => 1}[BigHash.at(1)] }

class NoEql < Time
  undef_method :eql?
end
t { {NoEql.at(1) => 1}[NoEql.at(1)] }

class Boom < Time
  def hash = raise("boom")
end
t { {Boom.at(1) => 1} }
