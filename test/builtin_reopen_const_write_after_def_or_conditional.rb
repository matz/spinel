LIM = 1
class Integer
  def a = LIM
  LIM = 3                      # the write is after the def, before the call
end
p 5.a
class Integer
  LIM2 = 4 if ARGV.size < 5    # runs
  def b = LIM2
end
LIM2 = 0
p 5.b
