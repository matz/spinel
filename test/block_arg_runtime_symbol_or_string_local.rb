# `&sym` with a Symbol made at run time in a local that may also hold a
# String: the proc sends the Symbol's name, whatever method it names.
class T
  def secret = "s"
  def other = "o"
end
sym = ["sec", "ret"].join.to_sym
sym = "x" if ARGV.size > 99
p [T.new].map(&sym)

names = [["oth", "er"].join.to_sym, "upcase"]
names.each do |n|
  begin
    p [T.new, "ab"].map { |v| v.respond_to?(n) ? [v].map(&n).first : :none }
  rescue TypeError => e
    p e.message
  end
end
