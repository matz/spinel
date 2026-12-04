# A class nothing constructs, with methods named like builtin ones that
# answer another type, leaves the builtin call on a value of more than one
# type as it is: no object of the class can be the receiver.
s = [1, +"cd"][1]
p s.grapheme_clusters
p s.each_grapheme_cluster.to_a
p s.hex
p s.oct
p s.start_with?("c")
p s.end_with?("c")

t = [+"abc", 7][0]
t[1..1] = "Z"
p t
t = [+"abc", 7][0]
begin
  t[7..9] = "Z"
rescue RangeError => e
  p e.message
end
a = [[1, 2, 3], 7][0]
a[1..1] = [9]
p a
b = [[1, 2, 3], 7][0]
b[1...] = 4
p b

pid = spawn("/usr/bin/false")
st = Process.waitpid2(pid)[1]
p st.exitstatus
p st.termsig

ns = nil
ns = "ab" if ARGV.size > 99
p(ns&.each_char { |c| c })

class Catcher
  def method_missing(m, *args) = args
end
o = [Catcher.new, 1][0]
p o.send("get" + "_z", 1)

class Unbuilt
  def grapheme_clusters = Object.new
  def each_grapheme_cluster(*a) = Object.new
  def hex(*a) = Object.new
  def oct(*a) = Object.new
  def start_with?(*a) = Object.new
  def end_with?(*a) = Object.new
  def []=(a, b)
    Object.new
  end
  def exitstatus = 2.5
  def termsig = 2.5
  def each_char = 2.5
  def pop = 1
  def shift = 1
end
