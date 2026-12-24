# A private method of an exception subclass stays private on a value that holds the object as an exception.
class Guarded < StandardError
  private def sec = 1
  protected def pro = 2
end
class Sub < Guarded; end
class Other
  def sec = 3
  def pro = 4
end
def t
  p yield
rescue NoMethodError => e
  p e.class, e.message
rescue NameError => e
  p e.class
end
[Guarded, Sub].each do |k|
  begin
    raise k
  rescue Guarded, IOError => e
    t { e.sec }
    t { e.pro }
    t { e.public_send(:sec) }
    t { e.send(:sec) }
  end
end
held = []
begin
  raise Sub
rescue Guarded => e
  held << e
end
held << Other.new
held.each do |x|
  t { x.sec }
  t { x.public_method(:sec).call }
end
