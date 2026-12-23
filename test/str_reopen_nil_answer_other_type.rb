# A String reopening's method whose name nil answers, with an answer of
# another type than nil's (`nil?` answering a Symbol): a receiver that may
# be nil takes nil's answer for nil.
class String
  def nil? = :no
  def frozen? = 5
end
x = ARGV.size > 5 ? "q" : nil
y = ARGV.size < 5 ? "q" : nil
p x.nil?, y.nil?
p x.frozen?, y.frozen?
p x.nil? ? 1 : 2
