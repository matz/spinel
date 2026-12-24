class Mailer
  def send(*a) = "SEND#{a.inspect}"
  def deliver = "delivered"
end
m = Mailer.new
def pick = ("de" + "liver").to_sym
p pick.to_proc.call(m)
