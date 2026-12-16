# A visibility word with literal names whose value a statement of a Kernel
# body reads changes the visibility as the word alone does, and answers
# its names.
module Kernel
  def zz = 1
  x = private(:zz)
  p x
  def yy = 2
  y = public(:yy)
  p y
  def ww = 3
  def vv = 4
  p [(private :ww, :vv)]
end
module Kernel
  public def puts2(*a) = "mine"
end
module Kernel
  [(private :puts2)]
end
p yy
[-> { Object.new.zz }, -> { Object.new.ww }, -> { Object.new.puts2 }].each do |f|
  f.call
rescue NoMethodError => e
  p e.message[0, 30]
end
