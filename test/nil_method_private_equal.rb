# A private == of NilClass, beside NilClass methods called on a variable that
# may be nil: the program's == takes no part in those calls.
class NilClass
  def upcase(a = 1) = a
  def num = 7

  private

  def ==(o) = raise("called with #{o.inspect}")
end

class Thing
  def num = 3
end

def text(i) = i > 0 ? "ab" : nil
def thing(i) = i > 0 ? Thing.new : nil

name = [:upcase, :to_s][ARGV.size]
[1, 0].each do |i|
  p text(i).upcase, text(i).send(name), thing(i).num
end
begin
  thing(0) == 1
rescue NoMethodError => e
  puts e.message
end
