# A computed send's miss on a class with a method_missing that answers some
# names and hands the rest to super: the arguments run once, ahead of either.

def note(x)
  puts "arg #{x}"
  x
end

class M
  def method_missing(n, *a) = n == :hi ? [:mm, a] : super
  def respond_to_missing?(n, priv = false) = n == :hi || super

  def go(n)
    public_send(n, note("m"))
  rescue NoMethodError => e
    puts e.message
  end
end
[:hi, :nope].each { |n| p M.new.go(n) }
