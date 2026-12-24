class Mailer
  def send(*a) = "SEND#{a.inspect}"
  def deliver = "delivered"
end
m = Mailer.new
s = :deliver
p [m].map(&s)
