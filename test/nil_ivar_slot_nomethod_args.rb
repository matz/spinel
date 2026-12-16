# A call on an instance variable slot that holds nil raises NoMethodError
# after its arguments have run, and a call without arguments has an empty
# NoMethodError#args.
class Holder
  def initialize
    @a = [1]
    @h = {}
    @s = +"x"
    @t = Thread.new { 1 }
  end

  def clear
    @a = nil
    @h = nil
    @s = nil
    @t = nil
  end

  def a_push = @a.push((puts "push arg"; 1))
  def a_size = @a.size
  def h_key = @h.key?((puts "key arg"; :k))
  def s_length = @s.length
  def t_value = @t.value
end

h = Holder.new
h.t_value
h.clear
%i[a_push h_key].each do |m|
  h.public_send(m)
rescue NoMethodError => e
  p [m, e.message, e.receiver]
end
%i[a_size s_length t_value].each do |m|
  h.public_send(m)
rescue NoMethodError => e
  p [m, e.message, e.args, e.receiver]
end
