# `method(name).call` with a name the run gives raises the capture's
# NameError for a missing method, and does not reach method_missing.
class Tok
  def a(x) = "a#{x}"
  def run(n) = method(n).call(1)
  def self.pick(n) = method(n).call(2)
  def self.b(x) = "b#{x}"
end

class SubTok < Tok
  def self.from_c(x) = "c#{x}"
end

class Ghost
  def method_missing(n, *a) = "mm #{n}"
  def run(n) = method(n).call(3)
end

names = [:a, :zzz, :b, :from_c]
names = names.reverse if ARGV.size > 5
p Tok.new.run(names[0])
p Tok.pick(names[2])
p SubTok.pick(names[3])
[-> { Tok.new.run(names[1]) }, -> { Tok.pick(names[1]) }, -> { Tok.new.run(names[2]) },
 -> { Tok.pick(names[3]) }, -> { Ghost.new.run(names[1]) }].each do |f|
  p f.call
rescue NameError => e
  p [e.class, e.message]
end
p Ghost.new.method([:method_missing, :zzz][ARGV.size]).call(:x, 4)
